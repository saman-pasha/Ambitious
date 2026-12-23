/* src/css/media.c -- media queries (Media Queries 4 and 5) and an img's sizes (src/css/media.h), read, reckoned and written as
   Chromium 159 does, headless: each answer here was measured there.

   A QUERY is a condition (features in parentheses, joined by and, or by or, not before one, nested), or a type (screen, print,
   any word) with not or only before it and a condition without or after it. What is no query is `not all`. A condition's answer
   is one of three: true, false, or unknown, which is neither and stays so under not. Unknown is what is in parentheses, or a
   function, and is no feature known: another name, a value the feature does not take, min- or max- where there is none.

   A FEATURE stands alone (its value is not 0 nor none), with a value (width: 40em), with min- or max-, or in a range from either
   side (40em <= width < 60em). md_features has them all: Chromium's names, the kind of each one's value or its words, and md_now
   what it is here. A length's unit is of the initial font (never the root's: em and rem are one) and of the viewport; its value
   may be any function of math (src/css/cssmath.c). Widths, heights and ratios are equal within a 64th of a px, but < and > are
   exact.

   ITS TEXT is written as it is read: names, words and units in lower case, numbers of six digits, a ratio's two parts, math
   simplified; what is unknown as the source has it. Conditions a thousand deep are read; deeper ones are unknown (Chromium's
   parser goes as deep as its stack).

   SIZES (HTML 4.8.4.3.2) is a list of source sizes, a condition before each but the last: the first whose condition is true
   and whose size is a length, not negative, by calc(), min(), max() or clamp() too; the viewport's width when there is none. */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <vector.pl>
#include "cssom.h"
#include "cssom_int.h"
#include "cssmath.h"
#include "media.h"

/* an answer: a query's truth, or nothing read */
enum { MA_FALSE, MA_TRUE, MA_UNKNOWN, MA_NONE };
enum { MD_DEPTH = 1000 };

/* ---- the features ---- */

/* a value's kind: a length; a ratio; a resolution; its number of dppx; a whole number, with min- and max- or without; 0 or 1;
   whether there are 3D transforms, 0 or 1; one of its words */
enum { MK_LENGTH, MK_RATIO, MK_RESOLUTION, MK_DPR, MK_WHOLE, MK_SEGMENTS, MK_GRID, MK_3D, MK_WORD };
enum { MF_WIDTH, MF_HEIGHT, MF_SCREEN_W, MF_SCREEN_H, MF_RATIO, MF_SCREEN_RATIO, MF_RESOLUTION, MF_DPR, MF_COLOR, MF_ZERO, MF_ONE,
       MF_LANDSCAPE, MF_SCHEME, MF_MOTION, MF_SCRIPTING, MF_FIRST, MF_SECOND, MF_THIRD, MF_NEITHER };
typedef struct md_fdef { const char *name; int kind, now; const char *words; } md_fdef;
static const md_fdef md_features[] = {
    { "width", MK_LENGTH, MF_WIDTH, 0 }, { "height", MK_LENGTH, MF_HEIGHT, 0 },
    { "device-width", MK_LENGTH, MF_SCREEN_W, 0 }, { "device-height", MK_LENGTH, MF_SCREEN_H, 0 },
    { "aspect-ratio", MK_RATIO, MF_RATIO, 0 }, { "device-aspect-ratio", MK_RATIO, MF_SCREEN_RATIO, 0 },
    { "resolution", MK_RESOLUTION, MF_RESOLUTION, 0 }, { "-webkit-device-pixel-ratio", MK_DPR, MF_DPR, 0 },
    { "color", MK_WHOLE, MF_COLOR, 0 }, { "color-index", MK_WHOLE, MF_ZERO, 0 }, { "monochrome", MK_WHOLE, MF_ZERO, 0 },
    { "horizontal-viewport-segments", MK_SEGMENTS, MF_ONE, 0 }, { "vertical-viewport-segments", MK_SEGMENTS, MF_ONE, 0 },
    { "grid", MK_GRID, MF_ZERO, 0 }, { "-webkit-transform-3d", MK_3D, MF_ONE, 0 },
    /* of words: what each is here by its place among them (MF_FIRST, MF_SECOND, MF_THIRD) or as the environment says */
    { "orientation", MK_WORD, MF_LANDSCAPE, "portrait landscape" },
    { "prefers-color-scheme", MK_WORD, MF_SCHEME, "light dark" },
    { "prefers-reduced-motion", MK_WORD, MF_MOTION, "no-preference reduce" },
    { "prefers-reduced-transparency", MK_WORD, MF_FIRST, "no-preference reduce" },
    { "prefers-contrast", MK_WORD, MF_FIRST, "no-preference more less custom" },
    { "forced-colors", MK_WORD, MF_FIRST, "none active" },
    { "hover", MK_WORD, MF_SECOND, "none hover" }, { "any-hover", MK_WORD, MF_SECOND, "none hover" },
    { "pointer", MK_WORD, MF_THIRD, "none coarse fine" }, { "any-pointer", MK_WORD, MF_THIRD, "none coarse fine" },
    { "scripting", MK_WORD, MF_SCRIPTING, "none initial-only enabled" },
    { "update", MK_WORD, MF_THIRD, "none slow fast" },
    { "overflow-block", MK_WORD, MF_SECOND, "none scroll paged" }, { "overflow-inline", MK_WORD, MF_SECOND, "none scroll" },
    { "display-mode", MK_WORD, MF_FIRST, "browser fullscreen standalone minimal-ui window-controls-overlay tabbed picture-in-picture unframed" },
    { "color-gamut", MK_WORD, MF_FIRST, "srgb p3 rec2020" }, { "dynamic-range", MK_WORD, MF_FIRST, "standard high" },
    { "device-posture", MK_WORD, MF_FIRST, "continuous folded" }, { "scan", MK_WORD, MF_NEITHER, "progressive interlace" }
};
enum { MD_FEATURES = sizeof md_features / sizeof md_features[0] };

/* what a feature is in e: a number, or its word's place (-1 none of them) */
static double md_now(const css_menv *e, int now) {
    switch (now) {
    case MF_WIDTH: return e->view_w;
    case MF_HEIGHT: return e->view_h;
    case MF_SCREEN_W: return e->screen_w;
    case MF_SCREEN_H: return e->screen_h;
    case MF_RESOLUTION: case MF_DPR: return e->dppx;
    case MF_COLOR: return 8;
    case MF_ONE: case MF_SECOND: return 1;
    case MF_THIRD: return 2;
    case MF_LANDSCAPE: return e->view_w > e->view_h;
    case MF_SCHEME: return e->dark != 0;
    case MF_MOTION: return e->reduce != 0;
    case MF_SCRIPTING: return e->scripting ? 2 : 0;
    case MF_NEITHER: return -1;
    default: return 0;
    }
}

void css_menv_font(css_menv *e, double em) {
    e->em = em;
    e->ex = em * 0.458984375;
    e->cap = em * 0.65478515625;
    e->ch = em / 2;
    e->ic = em;
    e->lh = em * 1.125;
}
/* the px one of each unit of a length is in e */
static void md_per(const css_menv *e, double *per) {
    for (int u = 0; u < CSS_U_N; u++) per[u] = css_mu_view(u, e->view_w, e->view_h, 0);
    per[CSS_U_EM] = per[CSS_U_REM] = e->em;
    per[CSS_U_EX] = per[CSS_U_REX] = e->ex;
    per[CSS_U_CAP] = per[CSS_U_RCAP] = e->cap;
    per[CSS_U_CH] = per[CSS_U_RCH] = e->ch;
    per[CSS_U_IC] = per[CSS_U_RIC] = e->ic;
    per[CSS_U_LH] = per[CSS_U_RLH] = e->lh;
}

/* ---- values ---- */

/* what is read: the environment, the px of its units, the text and its tokens, how deep in parentheses; and the tree of the
   last function of math read */
typedef struct md_rd { const css_menv *e; const char *p; const vector<css_omt> *tk; int depth; css_math m; double per[CSS_U_N]; } md_rd;
static void md_cat(vector<char> *out, const char *s) { append_range(*out, s, strlen(s)); }

/* a number, a dimension or a function of math [a, b): its kind (CSS_K_*), its value (in px for a length, dppx for a
   resolution), its unit, and its text; 0 when it is none */
static int md_number(md_rd *r, uint32_t a, uint32_t b, int how, double *v, int *unit, vector<char> *out) {
    a = css_omt_skip(r->tk, a, b);
    while (b > a && (*r->tk)[b - 1].t == OT_WS) b--;
    if (a >= b) return 0;
    css_omt t = (*r->tk)[a];
    if (t.t == OT_FUNC) {
        uint32_t x = css_math_read(&r->m, r->p, r->tk, a, b, how);
        int ok = 1;
        if (!x) return 0;
        *unit = 0;
        *v = css_math_value(&r->m, x, r->per, 0, 0, &ok);
        if (!ok) return 0;
        if (isnan(*v)) *v = 0;
        css_math_text(&r->m, x, out);
        return css_math_kind(&r->m, x);
    }
    if (a + 1 != b || (t.t != OT_NUM && t.t != OT_DIM)) return 0;
    vector<char> u;
    if (t.t == OT_DIM) css_omt_unit(r->p, &t, &u);
    int k = css_mu_of(data(u), len(u));
    if (k < 0 || k == CSS_U_PCT || (t.t == OT_DIM && k == CSS_U_NUM)) return 0;
    *unit = k;
    *v = css_mu_scale(k) != 0 ? t.v * css_mu_scale(k) : t.v * r->per[k];
    css_omx_num(t.v == 0 ? 0 : t.v, out);
    md_cat(out, css_mu_name(k));
    return css_mu_kind(k);
}

/* a value of a feature: its number (a ratio's two; a word's place), its unit */
typedef struct md_val { double v, d; int unit; } md_val;

/* the place of the word [a, b) among words, -1 when it is none of them */
static int md_word(const md_rd *r, const char *words, uint32_t a, uint32_t b, vector<char> *out) {
    vector<char> w;
    if (a + 1 != b || (*r->tk)[a].t != OT_IDENT) return -1;
    css_omt t = (*r->tk)[a];
    css_omt_text(r->p, &t, &w);
    int k = 0;
    for (size_t i = 0; words[i]; k++) {
        size_t e = i;
        while (words[e] && words[e] != ' ') e++;
        if (len(w) == e - i) {
            vector<char> lw;
            css_omx_lower(data(w), len(w), &lw);
            if (memcmp(data(lw), words + i, e - i) == 0) { append_range(*out, data(lw), len(lw)); return k; }
        }
        i = words[e] ? e + 1 : e;
    }
    return -1;
}
/* a ratio: a number, or two about a slash, none negative; 0 / 0 is 1 / 0 */
static int md_ratio(md_rd *r, uint32_t a, uint32_t b, md_val *v, vector<char> *out) {
    uint32_t k = a;
    while (k < b && !((*r->tk)[k].t == OT_DELIM && r->p[(*r->tk)[k].s] == '/')) {
        css_omt t = (*r->tk)[k];
        k = t.t == OT_FUNC && t.m < b ? t.m + 1 : k + 1;
    }
    vector<char> n, d;
    int unit;
    v->d = 1;
    if (md_number(r, a, k, 0, &v->v, &unit, &n) != CSS_K_NUM || ((*r->tk)[a].t == OT_NUM && v->v < 0)) return 0;
    if (k < b) {
        uint32_t q = css_omt_skip(r->tk, k + 1, b);
        if (md_number(r, q, b, 0, &v->d, &unit, &d) != CSS_K_NUM || ((*r->tk)[q].t == OT_NUM && v->d < 0)) return 0;
    } else push(d, '1');
    if (v->v == 0 && v->d == 0) { v->v = 1; clear(n); push(n, '1'); }
    append_range(*out, data(n), len(n));
    md_cat(out, " / ");
    append_range(*out, data(d), len(d));
    if (!(v->v > 0)) v->v = 0;
    if (!(v->d > 0)) v->d = 0;
    return 1;
}
/* a feature's value [a, b): 0 when it takes none such */
static int md_value(md_rd *r, const md_fdef *f, uint32_t a, uint32_t b, md_val *v, vector<char> *out) {
    a = css_omt_skip(r->tk, a, b);
    while (b > a && (*r->tk)[b - 1].t == OT_WS) b--;
    if (a >= b) return 0;
    css_omt t = (*r->tk)[a];
    v->v = 0;
    v->d = 1;
    v->unit = 0;
    if (f->kind == MK_WORD) return (v->v = md_word(r, f->words, a, b, out)) >= 0;
    if (f->kind == MK_RATIO) return md_ratio(r, a, b, v, out);
    int k = md_number(r, a, b, 0, &v->v, &v->unit, out);
    switch (f->kind) {
    case MK_LENGTH: return k == CSS_K_LEN || (k == CSS_K_NUM && v->v == 0);
    case MK_RESOLUTION: return k == CSS_K_RES && (t.t == OT_FUNC || v->v >= 0);
    case MK_DPR: case MK_3D: return k == CSS_K_NUM;
    default:
        if (k != CSS_K_NUM || (t.t == OT_NUM && f->kind != MK_GRID && !(t.f & OTF_INT))) return 0;
        if (t.t == OT_FUNC) v->v = floor(v->v + 0.5);
        return f->kind != MK_GRID || v->v == 0 || v->v == 1;
    }
}

/* ---- comparing ---- */

/* how the feature is to its value */
enum { MO_IS, MO_EQ, MO_LT, MO_LE, MO_GT, MO_GE };
static const char *const md_ops[] = { "", "=", "<", "<=", ">", ">=" };
static int md_cmp(double have, double v, int op, double slack) {
    switch (op) {
    case MO_LT: return have < v;
    case MO_LE: return have <= v + slack;
    case MO_GT: return have > v;
    case MO_GE: return have >= v - slack;
    default: return fabs(have - v) <= slack;
    }
}
static int md_holds(const md_rd *r, const md_fdef *f, const md_val *v, int op) {
    double have = md_now(r->e, f->now);
    switch (f->kind) {
    case MK_LENGTH: return md_cmp(have, v->v, op, 1.0 / 64);
    case MK_RATIO: {
        double w = f->now == MF_RATIO ? r->e->view_w : r->e->screen_w, h = f->now == MF_RATIO ? r->e->view_h : r->e->screen_h;
        return md_cmp(w * v->d, h * v->v, op, 1.0 / 64);
    }
    case MK_RESOLUTION: case MK_DPR: {
        /* as floats; dots a centimetre to two decimals */
        float a = (float)have, b = (float)v->v;
        if (v->unit == CSS_U_DPCM) { a = (float)(floor(0.5 + 100 * a) / 100); b = (float)(floor(0.5 + 100 * v->v) / 100); }
        return md_cmp(a, b, op, 0);
    }
    case MK_3D: return trunc(v->v) == have;
    default: return md_cmp(have, v->v, op, 0);
    }
}
/* a feature with no value: whether what it is is something */
static int md_alone(const md_rd *r, const md_fdef *f) {
    double have = md_now(r->e, f->now);
    if (f->kind == MK_RATIO) return 1;
    if (f->kind != MK_WORD) return have != 0;
    return have >= 0 && !(have == 0 && (strncmp(f->words, "none ", 5) == 0 || strncmp(f->words, "no-preference ", 14) == 0));
}

/* the place in md_features of the name [s, n), in lower case; *op MO_GE or MO_LE when min- or max- is before it (-webkit-min-
   and -webkit-max- where the name has -webkit-); -1 when it is none */
static int md_feature_of(const char *s, size_t n, int *op) {
    char b[48];
    *op = MO_IS;
    if (n >= sizeof b) return -1;
    memcpy(b, s, n);
    b[n] = 0;
    for (int k = 0; k < MD_FEATURES; k++) {
        const md_fdef *f = &md_features[k];
        if (strcmp(f->name, b) == 0) return k;
        size_t w = f->kind == MK_DPR ? 8 : 0;
        if (f->kind > MK_WHOLE || n <= w + 4 || strncmp(b, f->name, w) != 0 || strcmp(b + w + 4, f->name + w) != 0) continue;
        if (strncmp(b + w, "min-", 4) == 0) { *op = MO_GE; return k; }
        if (strncmp(b + w, "max-", 4) == 0) { *op = MO_LE; return k; }
    }
    return -1;
}

/* ---- a feature in its parentheses ---- */

/* a comparison at *i, past it: MO_IS when there is none */
static int md_op(const md_rd *r, uint32_t *i, uint32_t b) {
    if (*i >= b || (*r->tk)[*i].t != OT_DELIM) return MO_IS;
    char c = r->p[(*r->tk)[*i].s];
    if (c != '<' && c != '>' && c != '=') return MO_IS;
    (*i)++;
    if (c == '=') return MO_EQ;
    int also = *i < b && (*r->tk)[*i].t == OT_DELIM && r->p[(*r->tk)[*i].s] == '=';
    if (also) (*i)++;
    return c == '<' ? (also ? MO_LE : MO_LT) : also ? MO_GE : MO_GT;
}
/* a range with its value first, [i, b): value op name [op value], both ops one way */
static int md_range(md_rd *r, uint32_t i, uint32_t b, vector<char> *out) {
    uint32_t k = i;
    while (k < b && !((*r->tk)[k].t == OT_DELIM && strchr("<>=", r->p[(*r->tk)[k].s]))) {
        css_omt t = (*r->tk)[k];
        if ((t.t == OT_FUNC || t.t == OT_LPAREN || t.t == OT_LBRACK || t.t == OT_LBRACE) && t.m < b) k = t.m;
        k++;
    }
    uint32_t q = k;
    int op1 = md_op(r, &q, b), op2 = MO_IS, minmax;
    q = css_omt_skip(r->tk, q, b);
    if (op1 == MO_IS || q >= b || (*r->tk)[q].t != OT_IDENT) return MA_NONE;
    vector<char> w, nm, one, two;
    css_omt t = (*r->tk)[q];
    css_omt_text(r->p, &t, &w);
    css_omx_lower(data(w), len(w), &nm);
    int at = md_feature_of(data(nm), len(nm), &minmax);
    if (at < 0 || minmax != MO_IS) return MA_NONE;
    const md_fdef *f = &md_features[at];
    md_val v, v2;
    if (f->kind > MK_SEGMENTS || !md_value(r, f, i, k, &v, &one)) return MA_NONE;
    q = css_omt_skip(r->tk, q + 1, b);
    if (q < b) {
        op2 = md_op(r, &q, b);
        int same = (op1 == MO_LT || op1 == MO_LE) == (op2 == MO_LT || op2 == MO_LE);
        if (op2 == MO_IS || op1 == MO_EQ || op2 == MO_EQ || !same || !md_value(r, f, q, b, &v2, &two)) return MA_NONE;
    }
    push(*out, '(');
    append_range(*out, data(one), len(one));
    push(*out, ' ');
    md_cat(out, md_ops[op1]);
    push(*out, ' ');
    append_range(*out, data(nm), len(nm));
    if (op2 != MO_IS) {
        push(*out, ' ');
        md_cat(out, md_ops[op2]);
        push(*out, ' ');
        append_range(*out, data(two), len(two));
    }
    push(*out, ')');
    /* the first from the feature's side */
    int turned = op1 == MO_LT ? MO_GT : op1 == MO_LE ? MO_GE : op1 == MO_GT ? MO_LT : op1 == MO_GE ? MO_LE : op1;
    return md_holds(r, f, &v, turned) && (op2 == MO_IS || md_holds(r, f, &v2, op2));
}
/* the feature in the parentheses whose insides are [i, b), its parentheses written: MA_NONE when it is none */
static int md_feature(md_rd *r, uint32_t i, uint32_t b, vector<char> *out) {
    i = css_omt_skip(r->tk, i, b);
    while (b > i && (*r->tk)[b - 1].t == OT_WS) b--;
    if (i >= b) return MA_NONE;
    if ((*r->tk)[i].t != OT_IDENT) return md_range(r, i, b, out);
    vector<char> w, nm, val;
    css_omt t = (*r->tk)[i];
    css_omt_text(r->p, &t, &w);
    css_omx_lower(data(w), len(w), &nm);
    int minmax, op = MO_IS;
    int at = md_feature_of(data(nm), len(nm), &minmax);
    if (at < 0) return MA_NONE;
    const md_fdef *f = &md_features[at];
    i = css_omt_skip(r->tk, i + 1, b);
    md_val v;
    if (i < b) {
        if ((*r->tk)[i].t == OT_COLON) i++;
        else {
            op = md_op(r, &i, b);
            if (op == MO_IS || minmax != MO_IS || f->kind > MK_SEGMENTS) return MA_NONE;
        }
        if (!md_value(r, f, i, b, &v, &val)) return MA_NONE;
    } else if (minmax != MO_IS) return MA_NONE;
    push(*out, '(');
    append_range(*out, data(nm), len(nm));
    if (len(val)) {
        if (op == MO_IS) md_cat(out, ": ");
        else { push(*out, ' '); md_cat(out, md_ops[op]); push(*out, ' '); }
        append_range(*out, data(val), len(val));
    }
    push(*out, ')');
    return len(val) ? md_holds(r, f, &v, op == MO_IS ? minmax : op) : md_alone(r, f);
}

/* ---- conditions ---- */

static int md_condition(md_rd *r, uint32_t *i, uint32_t b, int allow_or, vector<char> *out);

/* whether [a, b) may be in parentheses at all: no string or URL that is broken off, no closer without its opener */
static int md_any(const md_rd *r, uint32_t a, uint32_t b) {
    for (; a < b; a++) {
        css_omt t = (*r->tk)[a];
        if (t.t == OT_BADSTR || t.t == OT_BADURL) return 0;
        if ((t.t == OT_RPAREN || t.t == OT_RBRACK || t.t == OT_RBRACE) && !(t.f & OTF_PAIR)) return 0;
    }
    return 1;
}
/* a condition's operand at *i, past it: parentheses round a condition or a feature, or else unknown, as is any function */
static int md_operand(md_rd *r, uint32_t *i, uint32_t b, vector<char> *out) {
    if (*i >= b) return MA_NONE;
    css_omt t = (*r->tk)[*i];
    if (t.t != OT_LPAREN && t.t != OT_FUNC) return MA_NONE;
    uint32_t e = t.m < b ? t.m : b, k = *i + 1;
    size_t at = len(*out);
    int a = MA_NONE;
    if (t.t == OT_LPAREN && r->depth < MD_DEPTH) {
        push(*out, '(');
        r->depth++;
        a = md_condition(r, &k, e, 1, out);
        r->depth--;
        if (a != MA_NONE && css_omt_skip(r->tk, k, e) == e) push(*out, ')');
        else {
            resize(*out, at);
            a = md_feature(r, *i + 1, e, out);
        }
    }
    if (a == MA_NONE) {
        if (!md_any(r, *i + 1, e)) return MA_NONE;
        size_t end = e < b ? (*r->tk)[e].e : (*r->tk)[b].s;
        append_range(*out, r->p + t.s, end - t.s);
        a = MA_UNKNOWN;
    }
    *i = e < b ? e + 1 : b;
    return a;
}
/* whether the word at i is w */
static int md_is(const md_rd *r, uint32_t i, uint32_t b, const char *w) {
    return i < b && (*r->tk)[i].t == OT_IDENT && css_omt_is(r->p, &(*r->tk)[i], w);
}
/* a condition at *i, as far as it goes, *i past it: its answer, MA_NONE when there is none */
static int md_condition(md_rd *r, uint32_t *i, uint32_t b, int allow_or, vector<char> *out) {
    uint32_t k = css_omt_skip(r->tk, *i, b);
    if (md_is(r, k, b, "not")) {
        k = css_omt_skip(r->tk, k + 1, b);
        md_cat(out, "not ");
        int a = md_operand(r, &k, b, out);
        *i = k;
        return a == MA_TRUE ? MA_FALSE : a == MA_FALSE ? MA_TRUE : a;
    }
    int a = md_operand(r, &k, b, out), join = MA_NONE;
    while (a != MA_NONE) {
        *i = k;
        /* and: one false is false; or: one true is true; and else one unknown is unknown */
        uint32_t j = css_omt_skip(r->tk, k, b);
        int rule = md_is(r, j, b, "and") ? MA_FALSE : allow_or && md_is(r, j, b, "or") ? MA_TRUE : MA_NONE;
        if (rule == MA_NONE || (join != MA_NONE && join != rule)) break;
        join = rule;
        j = css_omt_skip(r->tk, j + 1, b);
        md_cat(out, rule == MA_FALSE ? " and " : " or ");
        int c = md_operand(r, &j, b, out);
        a = c == MA_NONE ? c : a == rule || c == rule ? rule : a == MA_UNKNOWN || c == MA_UNKNOWN ? MA_UNKNOWN : !rule;
        k = j;
    }
    return a;
}

/* ---- queries ---- */

/* one query [i, b), and its text: whether it holds */
static int md_query(md_rd *r, uint32_t i, uint32_t b, vector<char> *out) {
    static const char *const reserved[] = { "not", "only", "and", "or", "layer" };
    size_t at = len(*out);
    uint32_t k = i;
    int a = md_condition(r, &k, b, 1, out);
    if (a != MA_NONE && css_omt_skip(r->tk, k, b) == b) return a == MA_TRUE;
    resize(*out, at);
    k = css_omt_skip(r->tk, i, b);
    int negated = md_is(r, k, b, "not"), only = md_is(r, k, b, "only"), ok = k < b;
    if (negated || only) k = css_omt_skip(r->tk, k + 1, b);
    if (k >= b || (*r->tk)[k].t != OT_IDENT) ok = 0;
    for (int w = 0; w < 5 && ok; w++) if (md_is(r, k, b, reserved[w])) ok = 0;
    if (ok) {
        vector<char> ty, low;
        css_omt t = (*r->tk)[k];
        css_omt_text(r->p, &t, &ty);
        css_omx_lower(data(ty), len(ty), &low);
        int all = css_omx_eq(data(low), len(low), "all", 3), here = all || css_omx_eq(data(low), len(low), "screen", 6);
        k = css_omt_skip(r->tk, k + 1, b);
        int cond = md_is(r, k, b, "and");
        if (negated || only) md_cat(out, negated ? "not " : "only ");
        if (!all || negated || only || !cond) {
            css_omx_ident(data(low), len(low), out);
            if (cond) md_cat(out, " and ");
        }
        a = MA_TRUE;
        if (cond) { k++; a = md_condition(r, &k, b, 0, out); }
        if (a != MA_NONE && css_omt_skip(r->tk, k, b) == b) return negated ? !here || a == MA_FALSE : here && a == MA_TRUE;
        resize(*out, at);
    }
    md_cat(out, "not all");
    return 0;
}
static void md_start(md_rd *r, const css_menv *e, const char *p, const vector<css_omt> *tk) {
    memset(r, 0, sizeof *r);
    r->e = e;
    r->p = p;
    r->tk = tk;
    md_per(e, r->per);
}
/* the comma at the top of [i, b), or b */
static uint32_t md_comma(const vector<css_omt> *tk, uint32_t i, uint32_t b) {
    while (i < b && (*tk)[i].t != OT_COMMA) {
        css_omt t = (*tk)[i];
        if (t.t == OT_FUNC || t.t == OT_LPAREN || t.t == OT_LBRACK || t.t == OT_LBRACE) i = t.m < b ? t.m : b - 1;
        i++;
    }
    return i;
}
int css_media_list(const css_menv *e, const char *p, const vector<css_omt> *tk, uint32_t a, uint32_t b, vector<char> *out) {
    if (css_omt_skip(tk, a, b) >= b) return 1;
    md_rd r;
    md_start(&r, e, p, tk);
    int any = 0;
    for (uint32_t i = a;; i++) {
        uint32_t c = md_comma(tk, i, b);
        if (i != a) md_cat(out, ", ");
        if (md_query(&r, i, c, out)) any = 1;
        i = c;
        if (i >= b) return any;
    }
}
int css_media_text(const css_menv *e, const char *t, size_t n, vector<char> *out) {
    vector<css_omt> tk;
    css_omt_tokens(t, n, &tk);
    return css_media_list(e, t, &tk, 0, (uint32_t)len(tk) - 1, out);
}

/* ---- sizes ---- */

/* the size [a, b), none negative: a length, or a function of math of lengths (a negative one's 0, an infinite one none), as wide
   as a box can be at most; -1 when it is none */
static double md_size(md_rd *r, uint32_t a, uint32_t b) {
    vector<char> text;
    double v = 0;
    int unit, k = a < b ? md_number(r, a, b, CSS_MATH_SIZES, &v, &unit, &text) : 0;
    int fn = k && (*r->tk)[a].t == OT_FUNC;
    if ((k != CSS_K_LEN && (k != CSS_K_NUM || v != 0 || fn)) || isinf(v) || (v < 0 && !fn)) return -1;
    return v < 0 ? 0 : v > 33554432 ? 33554432 : v;
}
double css_media_sizes(const css_menv *e, const char *t, size_t n) {
    vector<css_omt> tk;
    css_omt_tokens(t, n, &tk);
    uint32_t b = (uint32_t)len(tk) - 1, i = css_omt_skip(&tk, 0, b);
    md_rd r;
    md_start(&r, e, t, &tk);
    /* auto is for an image loaded lazily: another goes on past it, when a comma follows */
    if (md_is(&r, i, b, "auto")) {
        i = css_omt_skip(&tk, i + 1, b);
        if (i >= b || tk[i].t != OT_COMMA) return e->view_w;
        i++;
    }
    for (; i < b; i++) {
        uint32_t c = md_comma(&tk, i, b), z = c, end = c;
        /* its last part, the size; what is before it the condition */
        while (end > i && tk[end - 1].t == OT_WS) end--;
        for (uint32_t k = i; k < end; k++) {
            css_omt q = tk[k];
            if (q.t == OT_WS) continue;
            z = k;
            if (q.t == OT_FUNC || q.t == OT_LPAREN || q.t == OT_LBRACK || q.t == OT_LBRACE) k = q.m < end ? q.m : end;
        }
        double v = md_size(&r, z, end);
        if (v >= 0) {
            vector<char> text;
            uint32_t k = css_omt_skip(&tk, i, z);
            int a = k < z ? md_condition(&r, &k, z, 1, &text) : MA_TRUE;
            if (a == MA_TRUE && css_omt_skip(&tk, k, z) == z) return v;
        }
        i = c;
    }
    return e->view_w;
}
