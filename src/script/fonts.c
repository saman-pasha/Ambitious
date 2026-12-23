/* src/script/fonts.c -- document.fonts over the page's own @font-face rules (CSS Font Loading 3; Phase 12at, item 3).

   THE SET holds a FontFace for each rule that stands (a family and a src, its media's queries met), in the cascade's
   order, the same object as long as the rule is there. What each says of itself is its rule's descriptors as CSSOM writes
   them. A face the page made itself is not here: FontFace has no global yet (Phase 12bb), so a page that asks for it
   first goes on without.

   LOADED OR NOT. The loader fetches a web font as the cascade reads its rule, so a face is told by its use, as Chromium
   tells it: unloaded until the page's text is set in it or a script asks for it (load()), then loading until the task
   that says so has run, then loaded, or in error when none of its sources gave a font (local() gives none here). The
   first look at what the page's text is set in comes with the page's timers, after its load event: then the events
   loading, loadingdone and loadingerror, and ready's promise.

   A FONT ASKED FOR (check(), load()) is a font shorthand, read by CSSOM's parser; its families' faces are matched as CSS
   Fonts 4 (5.2) matches them: by stretch, style and weight, then by the unicode-range of each face of the best kind. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <ctype.h>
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
#include "idl/fonts.h"

void script_cssom_faces(js_vm *vm, vector<uint32_t> *out);
int script_cssom_face(js_vm *vm, uint32_t r, const char *name, vector<char> *out);
void script_cssom_face_base(js_vm *vm, uint32_t r, vector<char> *out);
int net_url_whole(const char *base, const char *ref, size_t n, int enc, vector<char> *out);
int script_view_style(struct js_host *h, uint32_t x, const char *name, size_t n, vector<char> *out);

enum { FC_UNLOADED, FC_LOADING, FC_LOADED, FC_ERROR };

static uint32_t fc_num(js_vm *vm, uint32_t o, uint32_t field) {
    jv v = idl_field(vm, o, field);
    return jv_is_num(v) ? (uint32_t)jv_dbl(v) : 0;
}
static uint32_t fc_kept(js_vm *vm, uint32_t o, uint32_t field) {
    jv v = idl_field(vm, o, field);
    if (jv_is_obj(v)) return jv_idx(v);
    uint32_t a = js_array_new(vm, 0);
    idl_set_field(vm, o, field, jv_obj(a));
    return a;
}

/* ---- the faces ---- */

/* the faces of the rules that stand now, kept on the set (an array); a rule's own as long as it is there */
static uint32_t fc_faces(js_vm *vm, uint32_t set) {
    vector<uint32_t> rules;
    script_cssom_faces(vm, &rules);
    uint32_t old = fc_kept(vm, set, KEPT_fonts_faces), n = vm->objs[old].b, at = 0;
    int same = n == len(rules);
    for (uint32_t i = 0; same && i < n; i++) same = fc_num(vm, jv_idx(js_array_get(vm, old, i)), KEPT_face_rule) == rules[i];
    if (same) return old;
    uint32_t now = js_array_new(vm, 0);
    for (size_t i = 0; i < len(rules); i++) {
        jv f = JV_UNDEF;
        for (uint32_t k = 0; k < n && f == JV_UNDEF; k++, at = (at + 1) % n) {
            jv g = js_array_get(vm, old, at);
            if (fc_num(vm, jv_idx(g), KEPT_face_rule) == rules[i]) f = g;
        }
        if (f == JV_UNDEF) {
            uint32_t o = idl_new(vm, IDL_FontFace, 0);
            idl_set_field(vm, o, KEPT_face_rule, jv_num(rules[i]));
            f = jv_obj(o);
        }
        js_array_push(vm, now, f);
    }
    idl_set_field(vm, set, KEPT_fonts_faces, jv_obj(now));
    return now;
}

/* the member FontFace's m is a descriptor of its rule, and what it says without one */
typedef struct fc_desc { uint32_t m; const char *name, *none; } fc_desc;
static const fc_desc fc_descs[] = {
    { FontFace_family, "font-family", "" }, { FontFace_style, "font-style", "normal" }, { FontFace_weight, "font-weight", "normal" },
    { FontFace_stretch, "font-stretch", "normal" }, { FontFace_unicodeRange, "unicode-range", "U+0-10FFFF" }, { FontFace_variant, "font-variant", "normal" },
    { FontFace_featureSettings, "font-feature-settings", "normal" }, { FontFace_variationSettings, "font-variation-settings", "normal" },
    { FontFace_display, "font-display", "auto" }, { FontFace_ascentOverride, "ascent-override", "normal" },
    { FontFace_descentOverride, "descent-override", "normal" }, { FontFace_lineGapOverride, "line-gap-override", "normal" },
    { FontFace_sizeAdjust, "size-adjust", "100%" } };
enum { FC_DESCS = 13 };

/* a family's name as it is meant: out of its quotes, its escapes read */
static void fc_unquote(const char *s, size_t n, vector<char> *out) {
    clear(*out);
    if (n >= 2 && (s[0] == '"' || s[0] == '\'') && s[n - 1] == s[0]) { s++; n -= 2; }
    for (size_t i = 0; i < n; i++) {
        if (s[i] == '\\' && i + 1 < n) i++;
        push(*out, s[i]);
    }
}
/* a face's descriptor: what a script gave it, else its rule's, else the initial one */
static void fc_said(js_vm *vm, uint32_t f, uint32_t k, vector<char> *out) {
    jv given = idl_field(vm, f, KEPT_face_given);
    clear(*out);
    if (jv_is_obj(given)) {
        jv v = js_array_get(vm, jv_idx(given), k);
        if (jv_is_str(v)) { js_str_to_utf8(vm, jv_idx(v), out); return; }
    }
    if (!script_cssom_face(vm, fc_num(vm, f, KEPT_face_rule), fc_descs[k].name, out)) append_range(*out, fc_descs[k].none, strlen(fc_descs[k].none));
    if (k == 0) {
        vector<char> t;
        fc_unquote(data(*out), len(*out), &t);
        clear(*out);
        append_range(*out, data(t), len(t));
    }
}

/* the end of the list's item that starts at i (a comma not in quotes or parentheses, or the end) */
static size_t fc_item(const char *s, size_t n, size_t i) {
    int depth = 0;
    for (; i < n && (depth || s[i] != ','); i++) {
        if (s[i] == '"' || s[i] == '\'') {
            char q = s[i];
            for (i++; i < n && s[i] != q; i++) if (s[i] == '\\') i++;
        } else if (s[i] == '(') depth++;
        else if (s[i] == ')') depth--;
    }
    return i < n ? i : n;
}
/* the loader's font of a rule's src: the first of its url()s of a format the painter reads whose resource is a font; 0 none */
static uint32_t fc_resource(js_vm *vm, uint32_t rule) {
    const net_loader *nt = vm->host->nt;
    vector<char> src, base;
    if (!script_cssom_face(vm, rule, "src", &src)) return 0;
    script_cssom_face_base(vm, rule, &base);
    push(base, 0);
    for (size_t i = 0; i < len(src);) {
        size_t e = fc_item(data(src), len(src), i), a = i;
        while (a < e && sh_ws(src[a])) a++;
        i = e + 1;
        if (e - a < 5 || memcmp(data(src) + a, "url(", 4) != 0) continue;
        size_t b = a + 4;
        while (b < e && src[b] != ')') { if (src[b] == '"') for (b++; b < e && src[b] != '"'; b++) if (src[b] == '\\') b++; b++; }
        vector<char> ref, url, f;
        append_range(f, data(src) + b, e > b ? e - b : 0);
        push(f, 0);
        if (strstr(data(f), "format(") && !strstr(data(f), "truetype") && !strstr(data(f), "opentype") && !strstr(data(f), "woff")) continue;
        fc_unquote(data(src) + a + 4, b > a + 4 ? b - a - 4 : 0, &ref);
        if (!net_url_whole(data(base), data(ref), len(ref), -1, &url)) continue;
        push(url, 0);
        uint32_t r = script_url_resource(nt, data(url));
        if (!r || nt->resource[r].body.len < 4) continue;
        const char *m = bytes_ptr(nt, nt->resource[r].body);
        if (memcmp(m, "\0\1\0\0", 4) == 0 || memcmp(m, "true", 4) == 0 || memcmp(m, "OTTO", 4) == 0 || memcmp(m, "wOFF", 4) == 0 || memcmp(m, "wOF2", 4) == 0) return r;
    }
    return 0;
}
/* some text of the page's view asks for a family by its name */
static int fc_wanted(js_vm *vm, const vector<char> *name) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    vector<char> list, one;
    uint32_t had = 0;
    if (!len(*name)) return 0;
    for (size_t i = 0; i < len(h->vfrags); i++) {
        uint32_t x = h->vfrags[i].node;
        if (!x || x >= d->node_len || d->node[x].kind != DOM_NODE_KIND_TEXT || d->node[x].parent == had) continue;
        had = d->node[x].parent;
        if (!script_view_style(h, had, "font-family", 11, &list)) continue;
        for (size_t at = 0; at < len(list);) {
            size_t e = fc_item(data(list), len(list), at), a = at;
            while (a < e && sh_ws(list[a])) a++;
            fc_unquote(data(list) + a, e - a, &one);
            if (len(one) == len(*name) && sh_ci_eq(data(one), data(*name), len(one))) return 1;
            at = e + 1;
        }
    }
    return 0;
}
/* the page's text, as its view last was, is set in the face, or asks for it when it has no font to be set in */
static int fc_shown(js_vm *vm, uint32_t f) {
    const struct js_host *h = vm->host;
    uint32_t r = fc_resource(vm, fc_num(vm, f, KEPT_face_rule));
    for (size_t i = 0; r && i < len(h->vfonts); i++) if (h->vfonts[i] == r) return 1;
    if (r) return 0;
    vector<char> name;
    fc_said(vm, f, 0, &name);
    return fc_wanted(vm, &name);
}
static uint32_t fc_state(js_vm *vm, uint32_t f) {
    uint32_t s = fc_num(vm, f, KEPT_face_state);
    return s < FC_LOADED && fc_shown(vm, f) ? (fc_resource(vm, fc_num(vm, f, KEPT_face_rule)) ? FC_LOADED : FC_ERROR) : s;
}

/* ---- loading ---- */

/* a face begins to load: the page is told so by two tasks, the loads begun and done; one whose file another face has loaded
   is there at once */
static void fc_begin(js_vm *vm, uint32_t set, uint32_t f) {
    if (fc_num(vm, f, KEPT_face_state) != FC_UNLOADED) return;
    uint32_t now = fc_kept(vm, set, KEPT_fonts_loading), had = fc_kept(vm, set, KEPT_fonts_had), n = vm->objs[had].b;
    uint32_t r = n ? fc_resource(vm, fc_num(vm, f, KEPT_face_rule)) : 0, there = 0;
    for (uint32_t i = 0; r && i < n && !there; i++) there = jv_dbl(js_array_get(vm, had, i)) == r;
    idl_set_field(vm, f, KEPT_face_state, jv_num(there ? FC_LOADED : FC_LOADING));
    js_array_push(vm, now, jv_obj(f));
    if (vm->objs[now].b > 1) return;
    /* a ready promise kept by then is another's: the next is a new one */
    jv p = idl_field(vm, set, KEPT_fonts_ready);
    if (jv_is_obj(p) && vm->objs[jv_idx(p)].a != JP_PENDING) idl_set_field(vm, set, KEPT_fonts_ready, JV_UNDEF);
    sh_task_call(vm, 0, jv_obj(idl_native(vm, NATIVE_fonts_begun, JV_UNDEF)), JV_UNDEF);
    sh_task_call(vm, 0, jv_obj(idl_native(vm, NATIVE_fonts_done, JV_UNDEF)), JV_UNDEF);
}
/* the faces the page's text has been set in, or asked for, since the last look begin to load */
static void fc_look(js_vm *vm, uint32_t set) {
    if (!len(vm->host->vfrags)) return;
    uint32_t a = fc_faces(vm, set), n = vm->objs[a].b;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t f = jv_idx(js_array_get(vm, a, i));
        if (fc_num(vm, f, KEPT_face_state) == FC_UNLOADED && fc_shown(vm, f)) fc_begin(vm, set, f);
    }
}
static void fc_event(js_vm *vm, uint32_t set, const char *type, uint32_t faces) {
    jv ev = sh_event_of(vm, IDL_FontFaceSetLoadEvent, js_atom_ascii(vm, type), EV_TRUSTED);
    idl_set_field(vm, jv_idx(ev), FontFaceSetLoadEvent_fontfaces, idl_frozen(vm, faces));
    sh_dispatch(vm, sh_target_of(vm, set), ev);
}
static jv fc_error(js_vm *vm) {
    sh_dom_error(vm, "NetworkError", "A network error occurred.");
    jv e = vm->exception;
    vm->throwing = 0;
    vm->exception = JV_UNDEF;
    return e;
}
/* a face's loaded promise, made when it is not there yet, settled as the face is */
static void fc_settle(js_vm *vm, uint32_t p, jv f, uint32_t state) {
    if (vm->objs[p].a != JP_PENDING) return;
    if (state == FC_ERROR) { vm->objs[p].c |= JPF_HANDLED; js_promise_settle(vm, p, 1, fc_error(vm)); }
    else if (state == FC_LOADED) js_promise_settle(vm, p, 0, f);
}
/* the loads done: each face loaded or not, the promises that wait, the events, ready */
static void fc_done(js_vm *vm, uint32_t set) {
    uint32_t now = fc_kept(vm, set, KEPT_fonts_loading), waits = fc_kept(vm, set, KEPT_fonts_waits), good = js_array_new(vm, 0), bad = js_array_new(vm, 0);
    if (vm->objs[now].b) sh_view(vm);
    for (uint32_t i = 0; i < vm->objs[now].b; i++) {
        jv f = js_array_get(vm, now, i);
        uint32_t p = jv_idx(idl_same(vm, jv_idx(f), AREA_fonts, FontFace_loaded));
        uint32_t r = fc_resource(vm, fc_num(vm, jv_idx(f), KEPT_face_rule)), state = r ? FC_LOADED : FC_ERROR;
        idl_set_field(vm, jv_idx(f), KEPT_face_state, jv_num(state));
        if (r) js_array_push(vm, fc_kept(vm, set, KEPT_fonts_had), jv_num(r));
        js_array_push(vm, state == FC_LOADED ? good : bad, f);
        fc_settle(vm, p, f, state);
    }
    idl_set_field(vm, set, KEPT_fonts_loading, JV_UNDEF);
    idl_set_field(vm, set, KEPT_fonts_waits, JV_UNDEF);
    for (uint32_t i = 0; i + 1 < vm->objs[waits].b; i += 2) {
        uint32_t p = jv_idx(js_array_get(vm, waits, i)), faces = jv_idx(js_array_get(vm, waits, i + 1)), failed = 0;
        for (uint32_t k = 0; k < vm->objs[faces].b; k++) failed |= fc_state(vm, jv_idx(js_array_get(vm, faces, k))) == FC_ERROR;
        js_promise_settle(vm, p, (int)failed, failed ? fc_error(vm) : jv_obj(faces));
    }
    sh_checkpoint(vm);
    fc_event(vm, set, "loadingdone", good);
    if (vm->objs[bad].b) fc_event(vm, set, "loadingerror", bad);
    jv p = idl_field(vm, set, KEPT_fonts_ready);
    if (jv_is_obj(p) && vm->objs[jv_idx(p)].a == JP_PENDING && !vm->objs[fc_kept(vm, set, KEPT_fonts_loading)].b) js_promise_settle(vm, jv_idx(p), 0, jv_obj(set));
}

/* ---- a font asked for ---- */

/* what a face is, or a font asks: a weight's and a stretch's range, its style (0 normal, 1 oblique, 2 italic) */
typedef struct fc_kind { double w0, w1, s0, s1; int style; } fc_kind;

static double fc_weight(const char *s) {
    return strncmp(s, "normal", 6) == 0 ? 400 : strncmp(s, "bold", 4) == 0 ? 700 : strtod(s, 0);
}
static double fc_stretch(const char *s) {
    static const char *const names[] = { "ultra-condensed", "extra-condensed", "condensed", "semi-condensed", "normal", "semi-expanded",
                                         "expanded", "extra-expanded", "ultra-expanded" };
    static const double part[] = { 50, 62.5, 75, 87.5, 100, 112.5, 125, 150, 200 };
    for (int i = 0; i < 9; i++) if (strncmp(s, names[i], strlen(names[i])) == 0) return part[i];
    double v = strtod(s, 0);
    return v > 0 ? v : 100;
}
static void fc_kind_of(const vector<char> *weight, const vector<char> *stretch, const vector<char> *style, fc_kind *k) {
    vector<char> t;
    const char *b;
    append_range(t, data(*weight), len(*weight));
    push(t, 0);
    b = strchr(data(t), ' ');
    k->w0 = fc_weight(data(t));
    k->w1 = b ? fc_weight(b + 1) : k->w0;
    clear(t);
    append_range(t, data(*stretch), len(*stretch));
    push(t, 0);
    b = strchr(data(t), ' ');
    k->s0 = fc_stretch(data(t));
    k->s1 = b ? fc_stretch(b + 1) : k->s0;
    k->style = len(*style) >= 6 && memcmp(data(*style), "italic", 6) == 0 ? 2 : len(*style) >= 7 && memcmp(data(*style), "oblique", 7) == 0 ? 1 : 0;
}
/* how far a face is from what is wanted, the nearest first (CSS Fonts 4, 5.2): stretch before style before weight */
static double fc_apart(const fc_kind *want, const fc_kind *f) {
    double s = want->s0, w = want->w0, ds, dw;
    if (s >= f->s0 && s <= f->s1) ds = 0;
    else if (s <= 100) ds = f->s1 < s ? s - f->s1 : 500 + f->s0 - s;
    else ds = f->s0 > s ? f->s0 - s : 500 + s - f->s1;
    if (w >= f->w0 && w <= f->w1) dw = 0;
    else if (w >= 400 && w <= 500) dw = f->w0 > w && f->w0 <= 500 ? f->w0 - w : f->w1 < w ? 1000 + w - f->w1 : 2000 + f->w0 - w;
    else if (w < 400) dw = f->w1 < w ? w - f->w1 : 1000 + f->w0 - w;
    else dw = f->w0 > w ? f->w0 - w : 1000 + w - f->w1;
    int st = want->style == f->style ? 0 : want->style == 2 ? (f->style == 1 ? 1 : 2) : want->style == 1 ? (f->style == 2 ? 1 : 2) : f->style;
    return ds * 1e6 + st * 1e4 + dw;
}
/* whether a face's unicode-range has one of the text's characters */
static int fc_covers(const vector<char> *range, const vector<uint32_t> *text) {
    const char *s = data(*range);
    size_t n = len(*range), i = 0;
    while (i < n) {
        while (i < n && s[i] != '+') i++;
        uint32_t a = 0, b = 0;
        size_t k = ++i;
        for (; k < n && (isxdigit((unsigned char)s[k]) || s[k] == '?'); k++) {
            uint32_t v = s[k] == '?' ? 0 : s[k] <= '9' ? (uint32_t)(s[k] - '0') : (uint32_t)((s[k] | 32) - 'a' + 10);
            a = a << 4 | v;
            b = b << 4 | (s[k] == '?' ? 15 : v);
        }
        if (k < n && s[k] == '-') for (b = 0, k++; k < n && isxdigit((unsigned char)s[k]); k++) b = b << 4 | (s[k] <= '9' ? (uint32_t)(s[k] - '0') : (uint32_t)((s[k] | 32) - 'a' + 10));
        for (size_t q = 0; q < len(*text); q++) if ((*text)[q] >= a && (*text)[q] <= b) return 1;
        i = k;
    }
    return 0;
}
/* the characters of an argument, each once in a row (an optional one's: a space) */
static int fc_text(js_vm *vm, jv v, vector<uint32_t> *out) {
    if (v == JV_UNDEF) { push(*out, 32u); return 1; }
    uint32_t s = js_to_string(vm, v);
    if (!s) return 0;
    js_str_flatten(vm, s);
    uint32_t off = vm->strs[s].off, n = vm->strs[s].len;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t c = vm->units[off + i];
        if (c >= 0xD800 && c < 0xDC00 && i + 1 < n && vm->units[off + i + 1] >= 0xDC00 && vm->units[off + i + 1] < 0xE000) c = 0x10000 + ((c - 0xD800) << 10) + (vm->units[off + ++i] - 0xDC00);
        if (!len(*out) || back(*out) != c) push(*out, c);
    }
    return 1;
}
/* a font shorthand read: its families and what it wants; 0 when it is none (var() and CSS's own words are none here) */
static int fc_font(const vector<char> *font, vector<char> *families, fc_kind *want) {
    css_om_dl dl;
    vector<char> weight, stretch, style;
    memset(&dl, 0, sizeof dl);
    if (!css_om_set(&dl, CSS_OM_B_STYLE, "font", 4, data(*font), len(*font), 0)) return 0;
    css_om_get(&dl, CSS_OM_B_STYLE, "font-family", 11, families);
    css_om_get(&dl, CSS_OM_B_STYLE, "font-weight", 11, &weight);
    css_om_get(&dl, CSS_OM_B_STYLE, "font-stretch", 12, &stretch);
    css_om_get(&dl, CSS_OM_B_STYLE, "font-style", 10, &style);
    static const char *const wide[] = { "inherit", "initial", "unset", "revert", "revert-layer" };
    for (int i = 0; i < 5; i++) if (len(*families) == strlen(wide[i]) && sh_ci_eq(data(*families), wide[i], strlen(wide[i]))) return 0;
    fc_kind_of(&weight, &stretch, &style, want);
    return len(*families) != 0;
}
/* the faces a font asks for, for a text: of each family named in turn those of its best kind that cover it (an array) */
static uint32_t fc_match(js_vm *vm, uint32_t set, const vector<char> *families, const fc_kind *want, const vector<uint32_t> *text) {
    uint32_t all = fc_faces(vm, set), n = vm->objs[all].b, out = js_array_new(vm, 0);
    vector<char> name, said, weight, stretch, style;
    for (size_t i = 0; i < len(*families);) {
        size_t e = fc_item(data(*families), len(*families), i), a = i, b = e;
        while (a < b && sh_ws((*families)[a])) a++;
        while (b > a && sh_ws((*families)[b - 1])) b--;
        i = e + 1;
        fc_unquote(data(*families) + a, b - a, &name);
        double best = -1;
        for (int pass = 0; pass < 2; pass++)
            for (uint32_t k = 0; k < n; k++) {
                jv f = js_array_get(vm, all, k);
                fc_kind is;
                fc_said(vm, jv_idx(f), 0, &said);
                if (len(said) != len(name) || !sh_ci_eq(data(said), data(name), len(name))) continue;
                fc_said(vm, jv_idx(f), 2, &weight);
                fc_said(vm, jv_idx(f), 3, &stretch);
                fc_said(vm, jv_idx(f), 1, &style);
                fc_kind_of(&weight, &stretch, &style, &is);
                double d = fc_apart(want, &is);
                if (!pass) { if (best < 0 || d < best) best = d; continue; }
                fc_said(vm, jv_idx(f), 4, &said);
                if (d == best && fc_covers(&said, text)) js_array_push(vm, out, f);
            }
    }
    return out;
}
/* check() and load(): the font and the text read, the faces; ~0 when it threw */
static uint32_t fc_asked(js_vm *vm, uint32_t set, uint32_t args, uint32_t argc, int check) {
    vector<char> font, families, m;
    vector<uint32_t> text;
    fc_kind want;
    uint32_t s = js_to_string(vm, js_arg(vm, args, argc, 0));
    if (!s || !fc_text(vm, js_arg(vm, args, argc, 1), &text)) return ~0u;
    js_str_to_utf8(vm, s, &font);
    if (fc_font(&font, &families, &want)) return fc_match(vm, set, &families, &want, &text);
    append_range(m, "Could not resolve '", 19);
    append_range(m, data(font), len(font));
    append_range(m, "' as a font.", 13);
    if (check) idl_throw_dom(vm, "SyntaxError", data(m));
    else sh_dom_error(vm, "SyntaxError", data(m));
    return ~0u;
}

/* ---- the members ---- */

static jv fc_ready(js_vm *vm, uint32_t set) {
    jv p = idl_field(vm, set, KEPT_fonts_ready);
    fc_look(vm, set);
    if (!jv_is_obj(p)) {
        p = jv_obj(js_promise_new(vm));
        idl_set_field(vm, set, KEPT_fonts_ready, p);
        /* a page with no face has nothing to wait for; else the first look at its text says */
        if (!vm->objs[fc_faces(vm, set)].b || (vm->host->ready >= 3 && !vm->objs[fc_kept(vm, set, KEPT_fonts_loading)].b)) js_promise_settle(vm, jv_idx(p), 0, jv_obj(set));
    }
    return p;
}
jv script_fonts_get(js_vm *vm, uint32_t m, uint32_t o) {
    vector<char> t;
    if (m == Document_fonts) {
        uint32_t set = idl_new(vm, IDL_FontFaceSet, 0);
        idl_set_field(vm, vm->global, KEPT_fonts_set, jv_obj(set));
        sh_task_call(vm, 0, jv_obj(idl_native(vm, NATIVE_fonts_seen, JV_UNDEF)), JV_UNDEF);
        return jv_obj(set);
    }
    if (m == FontFaceSet_ready) return fc_ready(vm, o);
    if (m == FontFaceSet_size) return jv_num(vm->objs[fc_faces(vm, o)].b);
    if (m == FontFaceSet_status) {
        fc_look(vm, o);
        return sh_cstr(vm, vm->objs[fc_kept(vm, o, KEPT_fonts_loading)].b ? "loading" : "loaded");
    }
    if (m == FontFace_status) {
        uint32_t s = fc_state(vm, o);
        return sh_cstr(vm, s == FC_UNLOADED ? "unloaded" : s == FC_LOADING ? "loading" : s == FC_LOADED ? "loaded" : "error");
    }
    if (m == FontFace_loaded) {
        uint32_t p = js_promise_new(vm), s = fc_num(vm, o, KEPT_face_state);
        fc_settle(vm, p, jv_obj(o), s);
        return jv_obj(p);
    }
    for (uint32_t k = 0; k < FC_DESCS; k++) if (fc_descs[k].m == m) { fc_said(vm, o, k, &t); return sh_str(vm, data(t), len(t)); }
    return JV_UNDEF;
}
/* a descriptor given anew: read as the rule's would be, kept on the face alone (what is drawn stays the rule's) */
void script_fonts_set(js_vm *vm, uint32_t m, uint32_t o, jv v) {
    vector<char> t, e;
    uint32_t s = js_to_string(vm, v);
    if (!s) return;
    js_str_to_utf8(vm, s, &t);
    for (uint32_t k = 0; k < FC_DESCS; k++) {
        if (fc_descs[k].m != m) continue;
        css_om_dl dl;
        memset(&dl, 0, sizeof dl);
        if (k && !css_om_set(&dl, CSS_OM_B_FONT_FACE, fc_descs[k].name, strlen(fc_descs[k].name), data(t), len(t), 0)) {
            append_range(e, "Failed to set '", 15);
            append_range(e, data(t), len(t));
            append_range(e, "' as a property value.", 23);
            idl_throw_dom(vm, "SyntaxError", data(e));
            return;
        }
        if (k) { clear(t); css_om_get(&dl, CSS_OM_B_FONT_FACE, fc_descs[k].name, strlen(fc_descs[k].name), &t); }
        js_array_set(vm, fc_kept(vm, o, KEPT_face_given), k, sh_str(vm, data(t), len(t)));
    }
}
/* new FontFaceSetLoadEvent(type, { fontfaces }): its faces a frozen array of its own */
jv script_fonts_new(js_vm *vm, uint32_t m, uint32_t iface, uint32_t args, uint32_t argc, jv newt) {
    (void)m;
    jv ev = script_nodes_new(vm, Event_new, iface, args, argc, newt);
    if (vm->throwing || !jv_is_obj(ev)) return ev;
    jv given = idl_field(vm, jv_idx(ev), FontFaceSetLoadEvent_fontfaces), f;
    uint32_t a = js_array_new(vm, 0);
    if (!jv_is_nullish(given) && given != JV_HOLE) {
        if (!jv_is_obj(given)) return idl_throw(vm, "Failed to read the 'fontfaces' property from 'FontFaceSetLoadEventInit': The provided value cannot be converted to a sequence.");
        jv walk = js_iter_of(vm, given);
        uint32_t it = vm->throwing ? 0 : jv_idx(walk);
        while (it && js_iter_step(vm, it, &f)) {
            if (!idl_is(vm, f, IDL_FontFace)) {
                js_iter_close(vm, it);
                return idl_throw(vm, "Failed to read the 'fontfaces' property from 'FontFaceSetLoadEventInit': Failed to convert value to 'FontFace'.");
            }
            js_array_push(vm, a, f);
        }
        if (vm->throwing) return JV_HOLE;
    }
    idl_set_field(vm, jv_idx(ev), FontFaceSetLoadEvent_fontfaces, idl_frozen(vm, a));
    return ev;
}
int script_fonts_pair(js_vm *vm, uint32_t o, uint32_t i, jv *k, jv *v) {
    uint32_t a = fc_faces(vm, o);
    if (i >= vm->objs[a].b) return 0;
    *k = *v = js_array_get(vm, a, i);
    return 1;
}
jv script_fonts_call(js_vm *vm, uint32_t m, uint32_t o, uint32_t args, uint32_t argc) {
    jv a0 = js_arg(vm, args, argc, 0);
    switch (m) {
    case FontFaceSet_check: {
        uint32_t faces = fc_asked(vm, o, args, argc, 1);
        if (faces == ~0u) return JV_HOLE;
        for (uint32_t i = 0; i < vm->objs[faces].b; i++) if (fc_state(vm, jv_idx(js_array_get(vm, faces, i))) != FC_LOADED) return JV_FALSE;
        return JV_TRUE;
    }
    case FontFaceSet_load: {
        uint32_t faces = fc_asked(vm, o, args, argc, 0), p, wait = 0;
        if (faces == ~0u) return JV_HOLE;
        p = js_promise_new(vm);
        for (uint32_t i = 0; i < vm->objs[faces].b; i++) {
            uint32_t f = jv_idx(js_array_get(vm, faces, i));
            fc_begin(vm, o, f);
            wait |= fc_num(vm, f, KEPT_face_state) != FC_LOADED;
        }
        if (!wait) { js_promise_settle(vm, p, 0, jv_obj(faces)); return jv_obj(p); }
        uint32_t waits = fc_kept(vm, o, KEPT_fonts_waits);
        js_array_push(vm, waits, jv_obj(p));
        js_array_push(vm, waits, jv_obj(faces));
        /* faces in error already, and none loading now: told with the next task */
        if (vm->objs[fc_kept(vm, o, KEPT_fonts_loading)].b == 0) sh_task_call(vm, 0, jv_obj(idl_native(vm, NATIVE_fonts_done, JV_UNDEF)), JV_UNDEF);
        return jv_obj(p);
    }
    case FontFaceSet_entries: case FontFaceSet_keys: case FontFaceSet_values:
        return sh_iterator(vm, IDL_FontFaceSet, o, m == FontFaceSet_entries ? SH_ENTRIES : m == FontFaceSet_keys ? SH_KEYS : SH_VALUES);
    case FontFaceSet_forEach: return sh_for_each(vm, IDL_FontFaceSet, o, a0, js_arg(vm, args, argc, 1));
    case FontFace_load: {
        jv set = idl_field(vm, vm->global, KEPT_fonts_set);
        if (jv_is_obj(set)) fc_begin(vm, jv_idx(set), o);
        return idl_same(vm, o, AREA_fonts, FontFace_loaded);
    }
    case FontFaceSet_clear: return JV_UNDEF;    /* the rules' faces stay, and there are no others */
    default: break;
    }
    /* add(), delete(), has() */
    uint32_t f = idl_is(vm, a0, IDL_FontFace);
    if (!f) return idl_throw(vm, "parameter 1 is not of type 'FontFace'.");
    if (m == FontFaceSet_add) return jv_obj(o);
    if (m == FontFaceSet_delete) return JV_FALSE;
    uint32_t a = fc_faces(vm, o);
    for (uint32_t i = 0; i < vm->objs[a].b; i++) if (js_array_get(vm, a, i) == a0) return JV_TRUE;
    return JV_FALSE;
}
/* the page's text looked at, once it is there */
static void fc_seen(js_vm *vm, uint32_t set) {
    if (vm->objs[fc_faces(vm, set)].b) {
        sh_view(vm);
        fc_look(vm, set);
    }
    jv p = idl_field(vm, set, KEPT_fonts_ready);
    if (jv_is_obj(p) && vm->objs[jv_idx(p)].a == JP_PENDING && !vm->objs[fc_kept(vm, set, KEPT_fonts_loading)].b) js_promise_settle(vm, jv_idx(p), 0, jv_obj(set));
}
jv script_fonts_native(js_vm *vm, uint32_t id, jv callee, jv thisv, uint32_t args, uint32_t argc) {
    (void)callee; (void)thisv; (void)args; (void)argc;
    jv set = idl_field(vm, vm->global, KEPT_fonts_set);
    if (!jv_is_obj(set)) return JV_UNDEF;
    if (id == NATIVE_fonts_seen) fc_seen(vm, jv_idx(set));
    else if (id == NATIVE_fonts_begun) fc_event(vm, jv_idx(set), "loading", js_array_new(vm, 0));
    else fc_done(vm, jv_idx(set));
    return JV_UNDEF;
}
