/* src/script/view.c -- what a page's scripts read of its rendering (CSSOM 9, CSSOM
   View 6 and 7): getComputedStyle's values, and the boxes getBoundingClientRect,
   getClientRects, offset* and client* read.

   ON DEMAND. The cascade and the layout run when a script asks and the DOM changed
   since they last ran -- a style sheet is the DOM's too: its element's text, a style
   attribute -- never on every read. A run's results are taken into the host (each
   style's computed values, every box, the lines' fragments) and its stores dropped at
   once; the reads after it are answered from the host until the DOM's revision moves.
   The page's own cascade and layout, after its scripts, are the command's
   (src/shell/main.c), as before.

   RESOLVED VALUES (CSSOM 9.3). width and height are the used ones, in px, of an element
   that has a box of its own (a block, an atomic inline, a table, a cell), its border box
   under box-sizing: border-box; an inline element's and an element not rendered's are
   the computed ones (auto). Margins and paddings are the used ones of a box; line-height
   is normal or the used px. Every other property is the computed value as the CSS module
   writes it, which is CSSOM's serialization: rgb() and rgba() colours, lengths in px.
   A property the cascade does not compute reads as the empty string, as does every
   property of an element in no rendered document.

   GEOMETRY. A box's border box, in page px: the viewport does not scroll, so page and
   viewport coordinates are one. An inline element's client rects are its part of each
   line: the union of its fragments' (an inline background's, an atomic inline's) and its
   descendants' text on that line, a rect a line. What is approximated: an inline
   element's horizontal padding and border are not in its rects, and its rects' height is
   its text's, the font's ascent and descent. */
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <stdlib.h>
#include <math.h>
#include <vector.pl>
#include <amb.pl>
amb_interface(dom);
amb_interface(net);
amb_interface(css);
amb_interface(layout);
amb_interface(script);
#include "../css/css.h"
#include "../net/url.h"
#include "../net/ask.h"
#include "../net/base.h"
#include "../dom/dom.h"
#include "../js/js.h"
#include "script.h"

void script_cssom_sync(struct js_host *h);
int sh_connected(const dom_document *d, uint32_t x);
void page_text_make(const dom_document *d, const css_style *st, const layout_tree *lt, page_text *pt);

/* the cascade's property of a CSS name (background-color): its number, or -1. The CSS
   module names a property by its enum's word (background_color), each border side's
   colour its own */
static int sv_prop(const char *name, size_t n) {
    char pn[64];
    for (int p = 0; p < 1000; p++) {
        snprintf(pn, sizeof pn, "%s", css_prop_name((css_prop)p));
        if (pn[0] == '?') return -1;
        if (strlen(pn) != n) continue;
        int same = 1;
        for (size_t i = 0; i < n && same; i++) if ((pn[i] == '_' ? '-' : pn[i]) != name[i]) same = 0;
        if (same) return p;
    }
    return -1;
}

/* a font-family list as CSSOM serializes it (CSS Fonts 4, 6.1): its families, a name of
   several words in double quotes, joined by ", ". The text is a font-family declaration's
   or a font shorthand's, whose list begins after its size (and line height) */
static int sv_space(char c) { return c == ' ' || c == '\t' || c == '\n'; }
static void sv_family(const char *s, size_t n, vector<char> *out) {
    clear(*out);
    static const char *const kw[] = { "xx-small", "x-small", "small", "medium", "large", "x-large", "xx-large", "smaller", "larger" };
    size_t i = 0, k = 0;
    while (k < n) {
        while (k < n && sv_space(s[k])) k++;
        size_t b = k;
        if (k >= n || s[k] == '"' || s[k] == '\'') break;
        while (k < n && !sv_space(s[k]) && s[k] != ',') k++;
        if (k < n && s[k] == ',') break;
        int size = (s[b] >= '0' && s[b] <= '9') || s[b] == '.';
        for (size_t q = 0; q < sizeof kw / sizeof kw[0]; q++) if (k - b == strlen(kw[q]) && memcmp(s + b, kw[q], k - b) == 0) size = 1;
        if (size) i = k;
    }
    while (i < n) {
        while (i < n && (sv_space(s[i]) || s[i] == ',')) i++;
        if (i >= n) break;
        vector<char> fam;
        int quoted = 0;
        if (s[i] == '"' || s[i] == '\'') {
            char q = s[i++];
            while (i < n && s[i] != q) push(fam, s[i++]);
            if (i < n) i++;
            quoted = 1;
            while (i < n && s[i] != ',') i++;
        } else {
            size_t b = i;
            while (i < n && s[i] != ',') i++;
            size_t e = i;
            while (e > b && sv_space(s[e - 1])) e--;
            /* a name not quoted: its words, one space between each */
            for (size_t c = b; c < e; c++) {
                if (sv_space(s[c])) { if (len(fam) && fam[len(fam) - 1] != ' ') { push(fam, ' '); quoted = 1; } continue; }
                push(fam, s[c]);
            }
        }
        if (!len(fam)) continue;
        if (len(*out)) append_range(*out, ", ", 2);
        if (quoted) push(*out, '"');
        append_range(*out, data(fam), len(fam));
        if (quoted) push(*out, '"');
    }
}

/* ---- a computed value's URLs (CSS Values 4, 4.5) ----
   Each url() is written with its URL whole, resolved against the sheet its declaration is in (the document's base for the
   document's own), in double quotes; one that is empty, or a fragment alone, as it is */

/* a url()'s text from i, after its (: into ref, its quotes, the white space about it and its escapes undone; the place
   after its ) */
static size_t sv_url_text(const char *s, size_t n, size_t i, vector<char> *ref) {
    while (i < n && sv_space(s[i])) i++;
    char q = 0;
    if (i < n && (s[i] == '"' || s[i] == '\'')) q = s[i++];
    while (i < n && (q ? s[i] != q : s[i] != ')' && !sv_space(s[i]))) {
        if (s[i] != '\\' || i + 1 >= n) { push(*ref, s[i++]); continue; }
        i++;
        uint32_t c = 0;
        int digits = 0;
        while (i < n && digits < 6 && isxdigit((unsigned char)s[i])) {
            c = c * 16 + (uint32_t)(s[i] <= '9' ? s[i] - '0' : (s[i] | 32) - 'a' + 10);
            i++;
            digits++;
        }
        if (!digits) { if (s[i] != '\n') push(*ref, s[i]); i++; continue; }
        if (i < n && sv_space(s[i])) i++;
        if (!c || c > 0x10ffff || (c >= 0xd800 && c < 0xe000)) c = 0xfffd;
        if (c < 0x80) push(*ref, (char)c);
        else {
            if (c >= 0x10000) { push(*ref, (char)(0xf0 | c >> 18)); push(*ref, (char)(0x80 | (c >> 12 & 63))); }
            else if (c >= 0x800) push(*ref, (char)(0xe0 | c >> 12));
            if (c >= 0x800) push(*ref, (char)(0x80 | (c >> 6 & 63)));
            else push(*ref, (char)(0xc0 | c >> 6));
            push(*ref, (char)(0x80 | (c & 63)));
        }
    }
    while (i < n && s[i] != ')') i++;
    return i < n ? i + 1 : n;
}

/* the URL a declaration's own are resolved against, and the encoding their queries are written in: its fetched sheet's, else
   the document's */
static void sv_decl_base(struct js_host *h, const css_style *st, uint32_t w, char *out, size_t cap, int *enc) {
    uint32_t r = w && w < st->decl_len ? st->decl[w].rule : 0, sh = r && r < st->rule_len ? st->rule[r].sheet : 0;
    out[0] = 0;
    *enc = net_encoding();
    if (sh && sh < st->sheet_len && st->sheet[sh].url.len) {
        amb_span u = st->sheet[sh].url;
        snprintf(out, cap, "%.*s", (int)u.len, text_ptr(st, u));
        *enc = st->sheet[sh].enc;
    } else if (h->nt) net_base_text(h->nt, h->page, out, cap);
}

static int sv_has_url(const char *s, size_t n) {
    for (size_t i = 0; i + 4 <= n; i++) if ((s[i] | 32) == 'u' && strncasecmp(s + i, "url(", 4) == 0) return 1;
    return 0;
}

/* the text s of a value whose declaration is w, its URLs so, onto out */
static void sv_urls(struct js_host *h, const css_style *st, uint32_t w, const char *s, size_t n, vector<char> *out) {
    char base[8400], abs[8400];
    int enc;
    sv_decl_base(h, st, w, base, sizeof base, &enc);
    for (size_t i = 0; i < n;) {
        if (s[i] == '"' || s[i] == '\'') {
            /* a string, copied */
            char q = s[i];
            do {
                if (s[i] == '\\' && i + 1 < n) push(*out, s[i++]);
                push(*out, s[i++]);
            } while (i < n && s[i] != q);
            if (i < n) push(*out, s[i++]);
            continue;
        }
        int word = i > 0 && (isalnum((unsigned char)s[i - 1]) || s[i - 1] == '-' || s[i - 1] == '_' || (s[i - 1] & 0x80));
        if (word || i + 4 > n || strncasecmp(s + i, "url(", 4) != 0) { push(*out, s[i++]); continue; }
        vector<char> ref;
        i = sv_url_text(s, n, i + 4, &ref);
        push(ref, 0);
        append_range(*out, "url(\"", 5);
        const char *u = data(ref);
        if (u[0] && u[0] != '#' && strncasecmp(u, "data:", 5) != 0 && net_url_resolve_enc(base, u, enc, abs, sizeof abs)) u = abs;
        for (size_t k = 0; u[k]; k++) {
            if (u[k] == '"' || u[k] == '\\') push(*out, '\\');
            push(*out, u[k]);
        }
        append_range(*out, "\")", 2);
    }
}

/* the declaration a value inherited is of: the property's of the nearest element above x (in the flat tree) that has one of its
   own. firsts, each element's first value plus 1, is made at the first call of a view */
static uint32_t sv_inherited_from(struct js_host *h, const css_style *st, uint32_t x, css_prop p, vector<uint32_t> *firsts) {
    const dom_document *d = h->d;
    if (!len(*firsts)) {
        resize(*firsts, (size_t)d->node_len, 0u);
        for (uint32_t e = 1; e < st->estyle_len; e++)
            if (st->estyle[e].live && st->estyle[e].node.index < d->node_len) (*firsts)[st->estyle[e].node.index] = st->estyle[e].first + 1;
    }
    for (uint32_t y = dom_flat_parent(d, x); y; y = dom_flat_parent(d, y)) {
        uint32_t f = (*firsts)[y];
        if (!f) return 0;
        if (st->cval[f - 1 + p].how != CSS_HOW_INHERITED) return st->cval[f - 1 + p].winner;
    }
    return 0;
}

static void sv_pct_margins(struct js_host *h, const layout_tree *t, uint32_t b, uint32_t x);
void script_view_update(struct js_host *h) {
    dom_document *d = h->d;
    if (h->view_held) return;
    /* the sheets the scripts changed told the cascade (src/script/cssom.c) */
    script_cssom_sync(h);
    if (h->view_ok && h->view_rev == dom_revision(d)) return;
    css_style st;
    layout_tree lt;
    css_init(&st, 1);
    layout_init(&lt, 1);
    css_cascade(&st, d, h->nt);
    layout_run(&lt, d, &st, h->nt, h->view_w, h->view_h);
    if (h->view_text) page_text_make(d, &st, &lt, &h->ptext);
    /* each element's style, each style's values once */
    clear(h->vstyle);
    resize(h->vstyle, (size_t)d->node_len, 0u);
    clear(h->vvals);
    clear(h->vtext);
    vector<uint32_t> run_of, firsts;
    for (uint32_t e = 1; e < st.estyle_len; e++) {
        if (!st.estyle[e].live) continue;
        uint32_t x = st.estyle[e].node.index, sid = st.estyle[e].style, first = st.estyle[e].first;
        if (x >= d->node_len) continue;
        if (sid >= len(run_of)) resize(run_of, (size_t)sid + 1, 0u);
        if (!run_of[sid]) {
            run_of[sid] = (uint32_t)len(h->vvals) + 1;
            for (uint32_t c = first; c < st.cval_len && st.cval[c].style == sid; c++) {
                sh_vval v;
                memset(&v, 0, sizeof v);
                v.prop = (uint32_t)st.cval[c].prop;
                v.unit = (uint32_t)st.cval[c].unit;
                v.how = (uint32_t)st.cval[c].how;
                v.num = st.cval[c].num;
                amb_span t = st.cval[c].text;
                v.off = (uint32_t)len(h->vtext);
                uint32_t w = st.cval[c].winner;
                if (st.cval[c].prop == CSS_PROP_FONT_FAMILY && st.cval[c].how == CSS_HOW_DECLARED && w) {
                    /* the family list as declared, which the cascade resolves to its generic family */
                    vector<char> fam, txt;
                    amb_span dt = st.decl[w].text;
                    append_range(txt, text_ptr(&st, dt), dt.len);
                    sv_family(data(txt), len(txt), &fam);
                    append_range(h->vtext, data(fam), len(fam));
                    v.len = (uint32_t)len(fam);
                } else if (v.unit == (uint32_t)CSS_UNIT_TEXT && st.cval[c].prop != CSS_PROP_CUSTOM && sv_has_url(text_ptr(&st, t), t.len)) {
                    vector<char> own_text;
                    append_range(own_text, text_ptr(&st, t), t.len);
                    if (st.cval[c].how == CSS_HOW_INHERITED) w = sv_inherited_from(h, &st, x, st.cval[c].prop, &firsts);
                    sv_urls(h, &st, w, data(own_text), len(own_text), &h->vtext);
                    v.len = (uint32_t)len(h->vtext) - v.off;
                } else {
                    append_range(h->vtext, text_ptr(&st, t), t.len);
                    v.len = t.len;
                }
                push(h->vvals, v);
            }
            sh_vval end;
            memset(&end, 0, sizeof end);
            end.prop = ~0u;
            push(h->vvals, end);
        }
        h->vstyle[x] = run_of[sid];
    }
    /* every element's box (its first), and the lines' fragments in their order */
    clear(h->vbox);
    resize(h->vbox, (size_t)d->node_len, 0u);
    clear(h->vboxes);
    clear(h->vfrags);
    for (uint32_t b = 1; b < lt.box_len; b++) {
        if (!lt.box[b].live || lt.box[b].kind == LAYOUT_BOX_KIND_VIEWPORT || lt.box[b].kind == LAYOUT_BOX_KIND_INLINE) continue;
        uint32_t x = lt.box[b].node.index;
        if (!x || x >= d->node_len || h->vbox[x]) continue;
        sh_vbox v;
        v.node = x;
        v.kind = (uint32_t)lt.box[b].kind;
        v.x = lt.box[b].x; v.y = lt.box[b].y; v.w = lt.box[b].w; v.h = lt.box[b].h;
        v.m[0] = lt.box[b].mt; v.m[1] = lt.box[b].mr; v.m[2] = lt.box[b].mb; v.m[3] = lt.box[b].ml;
        v.b[0] = lt.box[b].bt; v.b[1] = lt.box[b].br; v.b[2] = lt.box[b].bb; v.b[3] = lt.box[b].bl;
        v.p[0] = lt.box[b].pt; v.p[1] = lt.box[b].pr; v.p[2] = lt.box[b].pb; v.p[3] = lt.box[b].pl;
        push(h->vboxes, v);
        sv_pct_margins(h, &lt, b, x);
        h->vbox[x] = (uint32_t)len(h->vboxes);
    }
    for (uint32_t f = 1; f < lt.frag_len; f++) {
        if (!lt.frag[f].live || lt.frag[f].kind == LAYOUT_FRAG_KIND_MARKER) continue;
        sh_vfrag v;
        v.node = lt.frag[f].node.index;
        v.line = lt.frag[f].line;
        v.x = lt.frag[f].x; v.y = lt.frag[f].y; v.w = lt.frag[f].w; v.h = lt.frag[f].h;
        push(h->vfrags, v);
    }
    h->view_rev = dom_revision(d);
    h->view_ok = 1;
    h->view_runs++;
}

/* the element x's computed value of the property p: its index in vvals, or ~0 */
static uint32_t sv_val(const struct js_host *h, uint32_t x, uint32_t p) {
    if (x >= len(h->vstyle) || !h->vstyle[x]) return ~0u;
    for (uint32_t i = h->vstyle[x] - 1; i < len(h->vvals) && h->vvals[i].prop != ~0u; i++) if (h->vvals[i].prop == p) return i;
    return ~0u;
}
static int sv_val_is(const struct js_host *h, uint32_t i, const char *w) {
    size_t n = strlen(w);
    return i != ~0u && h->vvals[i].len == n && memcmp(data(h->vtext) + h->vvals[i].off, w, n) == 0;
}

/* the percentage margins of the box b, the element x's, whose container's width its widths and margins make up between them:
   each a part of that width, as Blink reports them, not the one the sum leaves (the layout's) */
static void sv_pct_margins(struct js_host *h, const layout_tree *t, uint32_t b, uint32_t x) {
    uint32_t pb = t->box[b].parent;
    if (!pb || !len(h->vboxes)) return;
    double w = t->box[pb].w, sum = t->box[b].ml + t->box[b].bl + t->box[b].pl + t->box[b].w + t->box[b].pr + t->box[b].br + t->box[b].mr;
    if (fabs(sum - w) > 0.01) return;
    for (int k = 1; k < 4; k += 2) {
        uint32_t i = sv_val(h, x, k == 1 ? CSS_PROP_MARGIN_RIGHT : CSS_PROP_MARGIN_LEFT);
        if (i != ~0u && h->vvals[i].unit == (uint32_t)CSS_UNIT_PERCENT) h->vboxes[len(h->vboxes) - 1].m[k] = h->vvals[i].num * w / 100;
    }
}

/* the element x's innerText, appended to out: its text as it is rendered (src/layout/text.c), made with every view from
   the first time a script asks for one; an element in no document has no rendering, and gives its textContent */
void script_view_text(struct js_host *h, uint32_t x, vector<char> *out) {
    if (sh_connected(h->d, x)) {
        if (!h->view_text) h->view_ok = 0;
        h->view_text = 1;
        script_view_update(h);
        page_text_inner(h->d, &h->ptext, x, out);
        return;
    }
    page_text none;
    page_text_inner(h->d, &none, x, out);
}

int script_view_fresh(struct js_host *h) { return h->view_ok && h->view_rev == dom_revision(h->d); }

int script_view_rendered(struct js_host *h, uint32_t x) {
    script_view_update(h);
    const dom_document *d = h->d;
    for (uint32_t y = x; y && y != 1; y = dom_flat_parent(d, y)) {
        uint32_t v = sv_val(h, y, CSS_PROP_DISPLAY);
        if (v == ~0u || sv_val_is(h, v, "none")) return 0;
    }
    return x && x < len(h->vstyle) && h->vstyle[x];
}

/* x's computed visibility is visible (not hidden, not collapse): what takes focus must be,
   as Chromium's IsFocusable has it */
int script_view_visible(struct js_host *h, uint32_t x) {
    script_view_update(h);
    uint32_t v = sv_val(h, x, CSS_PROP_VISIBILITY);
    return v == ~0u || !(sv_val_is(h, v, "hidden") || sv_val_is(h, v, "collapse"));
}

/* the element's box of its own, in vboxes plus 1: 0 for an inline element or one not
   rendered */
static uint32_t sv_box(struct js_host *h, uint32_t x) {
    script_view_update(h);
    return x < len(h->vbox) ? h->vbox[x] : 0;
}

/* a length as a layout unit holds it: a whole number of 1/64 px, toward zero, as Blink
   keeps every length (so 6% of 784px is 47.03125px there), the layout's own rounding
   noise absorbed */
static double sv_lu(double v) {
    if (v >= 0) return floor(v * 64 + 1e-6) / 64;
    return -floor(-v * 64 + 1e-6) / 64;
}
/* a number as CSSOM writes a px value: six significant digits, no -0 */
static void sv_px(vector<char> *out, double v) {
    char buf[64];
    v = sv_lu(v);
    if (v == 0) v = 0;
    int n = snprintf(buf, sizeof buf, "%.6gpx", v);
    if (n > 0) append_range(*out, buf, (size_t)n);
}

int script_view_style(struct js_host *h, uint32_t x, const char *name, size_t n, vector<char> *out) {
    clear(*out);
    script_view_update(h);
    int p = sv_prop(name, n);
    if (p < 0) return 0;
    if (p > CSS_PROP_CUSTOM) {
        /* a flow-relative property (CSS Logical 1): the physical one the element's writing mode and direction make it */
        uint32_t wi = sv_val(h, x, CSS_PROP_WRITING_MODE), di = sv_val(h, x, CSS_PROP_DIRECTION);
        int wm = sv_val_is(h, wi, "vertical-rl") ? CSS_WM_VRL : sv_val_is(h, wi, "vertical-lr") ? CSS_WM_VLR :
                 sv_val_is(h, wi, "sideways-rl") ? CSS_WM_SRL : sv_val_is(h, wi, "sideways-lr") ? CSS_WM_SLR : CSS_WM_HTB;
        p = css_logical_physical(p, wm, sv_val_is(h, di, "rtl"));
    }
    uint32_t i = sv_val(h, x, (uint32_t)p);
    if (i == ~0u) return 1;
    uint32_t b = sv_box(h, x);
    int rendered = b && script_view_rendered(h, x);
    sh_vval v = h->vvals[i];
    if (rendered) {
        sh_vbox bx = h->vboxes[b - 1];
        int border = sv_val_is(h, sv_val(h, x, CSS_PROP_BOX_SIZING), "border-box");
        if (p == CSS_PROP_WIDTH) { sv_px(out, bx.w + (border ? bx.p[1] + bx.p[3] + bx.b[1] + bx.b[3] : 0)); return 1; }
        if (p == CSS_PROP_HEIGHT) { sv_px(out, bx.h + (border ? bx.p[0] + bx.p[2] + bx.b[0] + bx.b[2] : 0)); return 1; }
        /* a margin or a padding: the used one where the computed one is auto or a
           percentage, as Blink resolves them; else the computed length */
        static const int margins[4] = { CSS_PROP_MARGIN_TOP, CSS_PROP_MARGIN_RIGHT, CSS_PROP_MARGIN_BOTTOM, CSS_PROP_MARGIN_LEFT };
        static const int paddings[4] = { CSS_PROP_PADDING_TOP, CSS_PROP_PADDING_RIGHT, CSS_PROP_PADDING_BOTTOM, CSS_PROP_PADDING_LEFT };
        int used = v.unit == (uint32_t)CSS_UNIT_AUTO || v.unit == (uint32_t)CSS_UNIT_PERCENT;
        for (int k = 0; k < 4 && used; k++) {
            if (p == margins[k]) { sv_px(out, bx.m[k]); return 1; }
            if (p == paddings[k]) { sv_px(out, bx.p[k]); return 1; }
        }
    }
    if (p == CSS_PROP_FONT_FAMILY) {
        /* the list the nearest element that declared one declared; else the default's name */
        const dom_document *d = h->d;
        uint32_t y = x;
        while (y && v.how == (uint32_t)CSS_HOW_INHERITED) {
            y = d->node[y].parent;
            uint32_t j = sv_val(h, y, (uint32_t)p);
            if (j == ~0u) break;
            v = h->vvals[j];
        }
        if (v.how != (uint32_t)CSS_HOW_DECLARED) { append_range(*out, "\"Times New Roman\"", 17); return 1; }
    }
    if (p == CSS_PROP_LINE_HEIGHT && v.unit == (uint32_t)CSS_UNIT_NUMBER) {
        uint32_t fs = sv_val(h, x, CSS_PROP_FONT_SIZE);
        sv_px(out, v.num * (fs != ~0u ? h->vvals[fs].num : 16));
        return 1;
    }
    append_range(*out, data(h->vtext) + v.off, v.len);
    return 1;
}

int script_view_border_box(struct js_host *h, uint32_t x, double *r) {
    uint32_t b = sv_box(h, x);
    if (!b || !script_view_rendered(h, x)) return 0;
    sh_vbox v = h->vboxes[b - 1];
    r[0] = sv_lu(v.x - v.p[3] - v.b[3]);
    r[1] = sv_lu(v.y - v.p[0] - v.b[0]);
    r[2] = sv_lu(v.w + v.p[1] + v.p[3] + v.b[1] + v.b[3]);
    r[3] = sv_lu(v.h + v.p[0] + v.p[2] + v.b[0] + v.b[2]);
    return 1;
}

int script_view_borders(struct js_host *h, uint32_t x, double *r) {
    uint32_t b = sv_box(h, x);
    if (!b || !script_view_rendered(h, x)) return 0;
    sh_vbox v = h->vboxes[b - 1];
    for (int k = 0; k < 4; k++) r[k] = sv_lu(v.b[k]);
    return 1;
}

int script_view_paddings(struct js_host *h, uint32_t x, double *r) {
    uint32_t b = sv_box(h, x);
    if (!b || !script_view_rendered(h, x)) return 0;
    sh_vbox v = h->vboxes[b - 1];
    for (int k = 0; k < 4; k++) r[k] = sv_lu(v.p[k]);
    return 1;
}

uint32_t script_view_rects(struct js_host *h, uint32_t x, double *r, uint32_t max) {
    if (!script_view_rendered(h, x)) return 0;
    if (max && script_view_border_box(h, x, r)) return 1;
    if (sv_box(h, x)) return 1;
    /* an inline element: its part of each line, in the lines' order */
    const dom_document *d = h->d;
    uint32_t n = 0, line = 0;
    for (size_t i = 0; i < len(h->vfrags); i++) {
        sh_vfrag f = h->vfrags[i];
        uint32_t c = f.node;
        while (c && c != x) c = d->node[c].parent;
        if (c != x) continue;
        if (n && f.line == line) {
            if (n > max) continue;
            size_t q = 4 * (size_t)(n - 1);
            double x1 = r[q] + r[q + 2], y1 = r[q + 1] + r[q + 3];
            if (f.x < r[q]) r[q] = f.x;
            if (f.y < r[q + 1]) r[q + 1] = f.y;
            if (f.x + f.w > x1) x1 = f.x + f.w;
            if (f.y + f.h > y1) y1 = f.y + f.h;
            r[q + 2] = x1 - r[q];
            r[q + 3] = y1 - r[q + 1];
            continue;
        }
        n++;
        line = f.line;
        if (n > max) continue;
        r[4 * (n - 1)] = f.x;
        r[4 * (n - 1) + 1] = f.y;
        r[4 * (n - 1) + 2] = f.w;
        r[4 * (n - 1) + 3] = f.h;
    }
    for (uint32_t i = 0; i < 4 * (n < max ? n : max); i++) r[i] = sv_lu(r[i]);
    return n;
}

/* x's rects as script_view_rects finds them, but in the layout of the document d, another
   than the host's (a copy of it as it was: src/script/input.c's click point), the host's
   view left as it is: x's border box, else its part of each line; their number */
uint32_t script_view_rects_of(struct js_host *h, dom_document *d, uint32_t x, double *r, uint32_t max) {
    css_style st;
    layout_tree lt;
    css_init(&st, 1);
    layout_init(&lt, 1);
    css_cascade(&st, d, h->nt);
    layout_run(&lt, d, &st, h->nt, h->view_w, h->view_h);
    for (uint32_t b = 1; b < lt.box_len; b++) {
        if (!lt.box[b].live || lt.box[b].node.index != x || lt.box[b].kind == LAYOUT_BOX_KIND_VIEWPORT || lt.box[b].kind == LAYOUT_BOX_KIND_INLINE) continue;
        if (max) {
            r[0] = sv_lu(lt.box[b].x - lt.box[b].pl - lt.box[b].bl);
            r[1] = sv_lu(lt.box[b].y - lt.box[b].pt - lt.box[b].bt);
            r[2] = sv_lu(lt.box[b].w + lt.box[b].pr + lt.box[b].pl + lt.box[b].br + lt.box[b].bl);
            r[3] = sv_lu(lt.box[b].h + lt.box[b].pt + lt.box[b].pb + lt.box[b].bt + lt.box[b].bb);
        }
        return 1;
    }
    uint32_t n = 0, line = 0;
    for (uint32_t f = 1; f < lt.frag_len; f++) {
        if (!lt.frag[f].live || lt.frag[f].kind == LAYOUT_FRAG_KIND_MARKER) continue;
        uint32_t c = lt.frag[f].node.index;
        while (c && c != x) c = d->node[c].parent;
        if (c != x) continue;
        double fx = lt.frag[f].x, fy = lt.frag[f].y, fw = lt.frag[f].w, fh = lt.frag[f].h;
        if (n && lt.frag[f].line == line) {
            if (n > max) continue;
            size_t q = 4 * (size_t)(n - 1);
            double x1 = r[q] + r[q + 2], y1 = r[q + 1] + r[q + 3];
            if (fx < r[q]) r[q] = fx;
            if (fy < r[q + 1]) r[q + 1] = fy;
            if (fx + fw > x1) x1 = fx + fw;
            if (fy + fh > y1) y1 = fy + fh;
            r[q + 2] = x1 - r[q];
            r[q + 3] = y1 - r[q + 1];
            continue;
        }
        n++;
        line = lt.frag[f].line;
        if (n > max) continue;
        r[4 * (n - 1)] = fx;
        r[4 * (n - 1) + 1] = fy;
        r[4 * (n - 1) + 2] = fw;
        r[4 * (n - 1) + 3] = fh;
    }
    for (uint32_t i = 0; i < 4 * (n < max ? n : max); i++) r[i] = sv_lu(r[i]);
    return n;
}

uint32_t script_view_runs(const struct js_host *h) { return h->view_runs; }

/* ---- what of an element is in sight (src/script/sight.c) ---- */

/* x has no box and no lines of its own: not rendered, or display: contents */
int script_view_bare(struct js_host *h, uint32_t x) {
    return !script_view_rendered(h, x) || sv_val_is(h, sv_val(h, x, CSS_PROP_DISPLAY), "contents");
}
/* x's lines run down the page */
int script_view_vertical(struct js_host *h, uint32_t x) {
    uint32_t w = sv_val(h, x, CSS_PROP_WRITING_MODE);
    return w != ~0u && !sv_val_is(h, w, "horizontal-tb");
}
static int sv_set(const struct js_host *h, uint32_t x, uint32_t p) {
    uint32_t i = sv_val(h, x, p);
    return i != ~0u && !sv_val_is(h, i, "none");
}
/* x is drawn as it is laid out, and wholly: visible, with no opacity, filter or transform on it or above it */
int script_view_plain(struct js_host *h, uint32_t x) {
    if (!script_view_visible(h, x)) return 0;
    for (uint32_t y = x; y && y != 1; y = dom_flat_parent(h->d, y)) {
        uint32_t o = sv_val(h, y, CSS_PROP_OPACITY);
        if ((o != ~0u && h->vvals[o].unit == (uint32_t)CSS_UNIT_NUMBER && h->vvals[o].num < 1) || sv_set(h, y, CSS_PROP_TRANSFORM) || sv_set(h, y, CSS_PROP_FILTER)) return 0;
    }
    return 1;
}
/* the element whose box x's is placed in: its parent; an absolute box's the nearest that is positioned, a fixed one's none,
   or for both the nearest that is transformed */
static uint32_t sv_container(const struct js_host *h, uint32_t x) {
    const dom_document *d = h->d;
    uint32_t p = sv_val(h, x, CSS_PROP_POSITION);
    int fixed = sv_val_is(h, p, "fixed"), out = fixed || sv_val_is(h, p, "absolute");
    for (uint32_t y = dom_flat_parent(d, x); y && y != 1; y = dom_flat_parent(d, y)) {
        if (!out || sv_set(h, y, CSS_PROP_TRANSFORM) || sv_set(h, y, CSS_PROP_PERSPECTIVE) || sv_set(h, y, CSS_PROP_FILTER)) return y;
        if (!fixed && !sv_val_is(h, sv_val(h, y, CSS_PROP_POSITION), "static")) return y;
    }
    return 0;
}
/* y's box cuts what overflows it: into r, its padding box. The root element's overflow, and the body's while the root's is
   visible, are the viewport's */
static int sv_cuts(const struct js_host *h, uint32_t y, double *r) {
    const dom_document *d = h->d;
    uint32_t b = y < len(h->vbox) ? h->vbox[y] : 0, up = d->node[y].parent;
    if (!b || up == 1) return 0;
    uint32_t v = sv_val(h, y, CSS_PROP_OVERFLOW_X), w = sv_val(h, y, CSS_PROP_OVERFLOW_Y);
    if ((v == ~0u || sv_val_is(h, v, "visible")) && (w == ~0u || sv_val_is(h, w, "visible"))) return 0;
    if (d->node[up].parent == 1 && sv_val_is(h, sv_val(h, up, CSS_PROP_OVERFLOW_X), "visible") && names_is(d, d->node[y].name, "body", 4)) return 0;
    sh_vbox q = h->vboxes[b - 1];
    r[0] = sv_lu(q.x - q.p[3]);
    r[1] = sv_lu(q.y - q.p[0]);
    r[2] = sv_lu(q.w + q.p[1] + q.p[3]);
    r[3] = sv_lu(q.h + q.p[0] + q.p[2]);
    return 1;
}
/* r cut to by: 0, and empty, when they do not touch (an edge in common is a touch) */
static int sv_cut(double *r, const double *by) {
    double x0 = r[0] > by[0] ? r[0] : by[0], y0 = r[1] > by[1] ? r[1] : by[1];
    double x1 = r[0] + r[2] < by[0] + by[2] ? r[0] + r[2] : by[0] + by[2], y1 = r[1] + r[3] < by[1] + by[3] ? r[1] + r[3] : by[1] + by[3];
    int hit = x1 >= x0 && y1 >= y0;
    r[0] = hit ? x0 : 0;
    r[1] = hit ? y0 : 0;
    r[2] = hit ? x1 - x0 : 0;
    r[3] = hit ? y1 - y0 : 0;
    return hit;
}
/* the rect seen of the element x cut by each box that clips it on the way up to the element root (0: the viewport), then by
   the root's (its padding box where it clips, else its border box) with its four margins on it (percent: a bit for each
   that is of a hundred of the root's size), which bounds is given: 1 when some of it, or an edge, is left; 0 none; -1 when
   root does not hold x's box */
int script_view_clip(struct js_host *h, uint32_t x, uint32_t root, const double *margin, uint32_t percent, double *seen, double *bounds) {
    int hit = 1;
    double r[4];
    r[0] = r[1] = 0;
    r[2] = h->view_w;
    r[3] = h->view_h;
    uint32_t y = sv_container(h, x);
    for (size_t steps = 0; y && y != root && steps <= h->d->node_len; steps++) {
        double c[4];
        if (hit && sv_cuts(h, y, c)) hit = sv_cut(seen, c);
        y = sv_container(h, y);
    }
    if (root) {
        if (y != root) return -1;
        if (!sv_cuts(h, root, r) && !script_view_border_box(h, root, r)) return -1;
    }
    for (int k = 0; k < 4; k++) {
        double m = percent >> k & 1u ? sv_lu(margin[k] * (k & 1 ? r[2] : r[3]) / 100) : margin[k];
        bounds[k] = m;
    }
    double t = bounds[0], e = bounds[1], b = bounds[2], l = bounds[3];
    bounds[0] = r[0] - l;
    bounds[1] = r[1] - t;
    bounds[2] = r[2] + l + e;
    bounds[3] = r[3] + t + b;
    if (hit) hit = sv_cut(seen, bounds);
    return hit;
}

/* the properties a computed style lists, in Chromium's order: by their names in CSS, -webkit-'s after the others.
   white-space, a shorthand there, is none of them */
static uint16_t sv_listed[CSS_NPROPS];
static uint32_t sv_nlisted;
static void sv_css_name(uint32_t p, char *out, size_t cap) {
    char n[64];
    snprintf(n, sizeof n, "%s", css_prop_name((css_prop)p));
    snprintf(out, cap, "%s%s", strncmp(n, "webkit_", 7) == 0 ? "-" : "", n);
    for (size_t i = 0; out[i]; i++) if (out[i] == '_') out[i] = '-';
}
static void sv_list(void) {
    char a[64], b[64];
    uint32_t n = 0;
    for (uint32_t p = 0; p < CSS_NPROPS && !sv_nlisted; p++) {
        sv_css_name(p, a, sizeof a);
        if (strcmp(a, "white-space") == 0) continue;
        uint32_t i = n++;
        for (; i > 0; i--) {
            sv_css_name(sv_listed[i - 1], b, sizeof b);
            if ((a[0] == '-') != (b[0] == '-') ? a[0] == '-' : strcmp(a, b) > 0) break;
            sv_listed[i] = sv_listed[i - 1];
        }
        sv_listed[i] = (uint16_t)p;
    }
    if (n) sv_nlisted = n;
}
/* the i-th's name, into out; 0 past the last */
int script_view_prop_name(uint32_t i, vector<char> *out) {
    char pn[64];
    clear(*out);
    sv_list();
    if (i >= sv_nlisted) return 0;
    sv_css_name(sv_listed[i], pn, sizeof pn);
    append_range(*out, pn, strlen(pn));
    return 1;
}
uint32_t script_view_props(void) {
    sv_list();
    return sv_nlisted;
}
