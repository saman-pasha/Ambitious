/* src/script/hit.c -- what is at a point of the page (CSSOM View 5's elementFromPoint and elementsFromPoint, and where a
   user's click lands; Phase 12at, item 3).

   THE HIT LIST. The view's layout is walked in the order CSS paints it (CSS 2.1, Appendix E, as Blink's hit test runs it
   backwards): a stacking context's own box, what is positioned in it below zero, its blocks' boxes, its floats, its lines
   and atomic boxes, then the rest of what is positioned by z-index and the tree's order; a float, an inline-block, a flex
   or a grid item is walked whole in its place. Each box and each part of a line leaves an entry: its element, its
   rectangle, and what it is seen through -- its transform, the overflow clips of its containing blocks, the clip-paths of
   its ancestors. What takes no pointer leaves none: visibility: hidden, pointer-events: none, an inert subtree, a face
   turned away. The list is made with the view, once a script or a click has asked, and kept with it.

   A POINT is a pixel, one by one from it, as Chromium tests it: mapped back through an entry's transform it is a quad,
   which must meet the entry's rectangle, inside its rounded corners, and each clip about it. The last entry it meets is
   what is hit: a text's is its parent element's. Of the list, elementsFromPoint gives each element once, a text none; an
   inline element a line shows no box of is met from its first fragment there to its last, and a line where nothing on it
   is, its block's.

   NOT HERE: the shapes of an inline SVG (the svg element answers for them), an image map's areas, the depth of planes that
   share a 3D space (the tree's order stands for it), an element scrolled (none is). */
#include <stdio.h>
#include <string.h>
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
#include "../dom/dom.h"
#include "../js/js.h"
#include "../paint/paint.h"
#include "host.h"
#include "script.h"
#include "idl.h"
#include "idl/hit.h"

void script_view_update(struct js_host *h);
void script_hit_build(struct js_host *h, const layout_tree *t);
int amb_box_clip_path(const layout_tree *t, uint32_t b, double *rr, double *rad, vector<double> *path, int *evenodd);

/* what the walk knows of each box: the clips about it and about what is in it (places in hclips, plus 1), its transform's
   places in hnums (the way back) and in m (the way there: whole, and within its 3D space), and what it is; of each NODE,
   whether it is an inline element out of its line's order (positioned) */
enum { HT_ATOMIC = 1, HT_GONE = 2, HT_ITEM = 4, HT_CONTEXT = 8, HT_POSITIONED = 16 };
typedef struct ht_work {
    vector<uint32_t> clip, kids, fx, mat, fwd;
    vector<double> m;
    vector<uint8_t> how, out;
    uint32_t outs, inert;
} ht_work;
/* a positioned box, or a part of a positioned inline element, of a stacking context: its z-index, its place in the tree */
typedef struct ht_item { int z; uint32_t seq, box, frag; } ht_item;

#define HTP struct js_host *h, __const layout_tree *t, ht_work *w
#define HTA h, t, w

static double ht_lu(double v) { return floor(v * 64 + 0.5) / 64; }

/* ---- what a box is ---- */

/* the element x takes the pointer: not pointer-events: none, no inert element about it */
static int ht_open(const struct js_host *h, const ht_work *w, uint32_t x) {
    const dom_document *d = h->d;
    if (script_view_has(h, x, CSS_PROP_POINTER_EVENTS, "none")) return 0;
    if (w->inert) for (uint32_t y = x; y; y = dom_flat_parent(d, y)) if (sh_is_elem(d, y) && sh_attr_z(d, y, "inert")) return 0;
    return 1;
}
/* a box whose children share its 3D space (paint.c's pt_p3d) */
static int ht_p3d(const layout_tree *t, uint32_t b) {
    return t->box[b].p3d && t->box[b].opacity >= 1 && !t->box[b].filter.len && !t->box[b].clip && !t->box[b].cpath.len && !t->box[b].fx.len;
}
static int ht_is_item(const layout_tree *t, uint32_t b) {
    uint32_t p = t->box[b].parent;
    return p && (t->box[p].kind == LAYOUT_BOX_KIND_FLEX || t->box[p].kind == LAYOUT_BOX_KIND_GRID);
}
/* the z-index box b is stacked by: a static flex or grid item's too, which layout does not keep */
static int ht_z(const struct js_host *h, const layout_tree *t, uint32_t b, int *isauto) {
    *isauto = t->box[b].z_auto;
    if (*isauto && t->box[b].position == LAYOUT_POSITION_STATIC && ht_is_item(t, b) && t->box[b].node.index && !t->box[b].pseudo &&
        !script_view_has(h, t->box[b].node.index, CSS_PROP_Z_INDEX, "auto")) {
        *isauto = 0;
        return (int)script_view_num(h, t->box[b].node.index, CSS_PROP_Z_INDEX);
    }
    return *isauto ? 0 : t->box[b].z;
}
static uint8_t ht_how(const struct js_host *h, const layout_tree *t, uint32_t b) {
    int isauto;
    uint8_t how = 0;
    ht_z(h, t, b, &isauto);
    if (t->box[b].position != LAYOUT_POSITION_STATIC) how |= HT_POSITIONED;
    if (!isauto || t->box[b].position == LAYOUT_POSITION_FIXED || t->box[b].position == LAYOUT_POSITION_STICKY || t->box[b].opacity < 1 ||
        t->box[b].transform.len || t->box[b].translate.len || t->box[b].rotate.len || t->box[b].scale.len || t->box[b].filter.len ||
        t->box[b].backdrop.len || t->box[b].persp.len || t->box[b].p3d || t->box[b].cpath.len || t->box[b].fx.len) how |= HT_CONTEXT;
    if (ht_is_item(t, b)) how |= HT_ITEM;
    return how;
}

/* ---- transforms: the whole way there (4 x 4), and the way back on the page's plane (3 x 3) ---- */

static void ht_mul(const double *a, const double *b, double *out) {
    double r[16];
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++) r[4 * i + j] = a[4 * i] * b[j] + a[4 * i + 1] * b[4 + j] + a[4 * i + 2] * b[8 + j] + a[4 * i + 3] * b[12 + j];
    memcpy(out, r, sizeof r);
}
static double ht_det3(double a, double b, double c, double d, double e, double f, double g, double p, double q) {
    return a * (e * q - f * p) - b * (d * q - f * g) + c * (d * p - e * g);
}
/* the inverse of m's effect on the plane z = 0; 0 when it has none (a box turned edge on) */
static int ht_back(const double *m, double *k) {
    double a = m[0], b = m[1], c = m[3], d = m[4], e = m[5], f = m[7], g = m[12], p = m[13], q = m[15];
    double det = ht_det3(a, b, c, d, e, f, g, p, q);
    if (!(fabs(det) > 1e-12)) return 0;
    k[0] = (e * q - f * p) / det; k[1] = (c * p - b * q) / det; k[2] = (b * f - c * e) / det;
    k[3] = (f * g - d * q) / det; k[4] = (a * q - c * g) / det; k[5] = (c * d - a * f) / det;
    k[6] = (d * p - e * g) / det; k[7] = (b * g - a * p) / det; k[8] = (a * e - b * d) / det;
    return 1;
}
/* the face of m's plane turned away (Blink's IsBackFaceVisible: the cofactor of z over the determinant) */
static int ht_turned(const double *m) {
    double c33 = ht_det3(m[0], m[1], m[3], m[4], m[5], m[7], m[12], m[13], m[15]), det = 0;
    for (int j = 0; j < 4; j++) {
        double s[9];
        int n = 0;
        for (int i = 1; i < 4; i++) for (int k = 0; k < 4; k++) if (k != j) s[n++] = m[4 * i + k];
        double v = m[j] * ht_det3(s[0], s[1], s[2], s[3], s[4], s[5], s[6], s[7], s[8]);
        det += j % 2 ? -v : v;
    }
    return det != 0 && c33 / det < 0;
}

/* ---- the clips and corners kept ---- */

/* the corners of box b's border box, or of its padding box (inner), rounded: their eight radii's place, 0 for none */
static uint32_t ht_corners(struct js_host *h, const layout_tree *t, uint32_t b, int inner) {
    double r[8] = { t->box[b].rtl, t->box[b].rtr, t->box[b].rbr, t->box[b].rbl, t->box[b].rtlv, t->box[b].rtrv, t->box[b].rbrv, t->box[b].rblv };
    double e[4] = { t->box[b].bt, t->box[b].br, t->box[b].bb, t->box[b].bl }, f = 1;
    double bw = t->box[b].w + t->box[b].pl + t->box[b].pr + e[1] + e[3], bh = t->box[b].h + t->box[b].pt + t->box[b].pb + e[0] + e[2];
    int any = 0;
    if (r[0] + r[1] > bw) f = fmin(f, bw / (r[0] + r[1]));
    if (r[3] + r[2] > bw) f = fmin(f, bw / (r[3] + r[2]));
    if (r[4] + r[7] > bh) f = fmin(f, bh / (r[4] + r[7]));
    if (r[5] + r[6] > bh) f = fmin(f, bh / (r[5] + r[6]));
    for (int k = 0; k < 8; k++) {
        r[k] *= f;
        if (inner) r[k] = fmax(0, r[k] - (k < 4 ? (k == 0 || k == 3 ? e[3] : e[1]) : (k < 6 ? e[0] : e[2])));
        if (r[k] > 0) any = 1;
    }
    if (!any) return 0;
    append_range(h->hnums, r, 8);
    return (uint32_t)len(h->hnums) - 7;
}
static uint32_t ht_clip_new(struct js_host *h, uint32_t up, uint32_t mat, const double *r) {
    sh_hclip c;
    memset(&c, 0, sizeof c);
    c.up = up;
    c.mat = mat;
    for (int k = 0; k < 4; k++) c.r[k] = r[k];
    push(h->hclips, c);
    return (uint32_t)len(h->hclips);
}
/* the clip of box b's clip-path, inside the clips up: a rectangle with corners or a path tested at the point itself */
static uint32_t ht_clip_path(struct js_host *h, const layout_tree *t, uint32_t b, uint32_t up, uint32_t mat) {
    double r[4] = { 0, 0, 0, 0 }, rad[8];
    vector<double> path;
    int evenodd = 0, kind = amb_box_clip_path(t, b, r, rad, &path, &evenodd);
    uint32_t c = ht_clip_new(h, up, mat, r);
    h->hclips[c - 1].path = 1;
    if (kind == 1) {
        h->hclips[c - 1].round = (uint32_t)len(h->hnums) + 1;
        append_range(h->hnums, rad, 8);
    } else if (kind == 2) {
        push(h->hnums, (double)len(path));
        h->hclips[c - 1].path = (uint32_t)len(h->hnums) + 1;
        push(h->hnums, (double)evenodd);
        append_range(h->hnums, data(path), len(path));
    }
    return c;
}

/* what box b is and what it is seen through, its parent's and its containing block's known */
static void ht_place(HTP, uint32_t b) {
    uint32_t p = t->box[b].parent, c = p;
    w->how[b] = (uint8_t)(w->how[b] | ht_how(h, t, b));
    if ((t->box[b].position == LAYOUT_POSITION_ABSOLUTE || t->box[b].position == LAYOUT_POSITION_FIXED) && t->box[b].cb) c = t->box[b].cb;
    uint32_t mat = w->mat[p], fwd = w->fwd[p], fx = w->fx[p], clip = w->kids[c];
    double own_m[16], up[32], back[9];
    int moved = amb_box_matrix(t, b, own_m);
    if (moved || (p && ht_p3d(t, p) && fwd)) {
        double whole[16], space[16];
        for (int k = 0; k < 32; k++) up[k] = fwd ? w->m[fwd - 1 + (uint32_t)k] : (k % 16) % 5 == 0 ? 1 : 0;
        if (!moved) for (int k = 0; k < 16; k++) own_m[k] = k % 5 == 0 ? 1 : 0;
        if (!p || !ht_p3d(t, p)) {
            /* flattened into its parent's plane, a 3D space of its own */
            for (int k = 0; k < 4; k++) { up[4 * k + 2] = 0; up[8 + k] = 0; }
            up[10] = 1;
            memcpy(space, own_m, sizeof space);
        } else {
            double s[16];
            for (int k = 0; k < 16; k++) s[k] = up[16 + k];
            ht_mul(s, own_m, space);
        }
        ht_mul(up, own_m, whole);
        if (!ht_back(whole, back) || (t->box[b].backface && ht_turned(space))) w->how[b] |= HT_GONE;
        fwd = (uint32_t)len(w->m) + 1;
        append_range(w->m, whole, 16);
        append_range(w->m, space, 16);
        mat = (uint32_t)len(h->hnums) + 1;
        append_range(h->hnums, back, 9);
    }
    double r[4];
    if (amb_box_css_clip(t, b, r)) fx = ht_clip_new(h, fx, mat, r);
    if (t->box[b].cpath.len) fx = ht_clip_path(h, t, b, fx, mat);
    w->mat[b] = mat;
    w->fwd[b] = fwd;
    w->fx[b] = fx;
    w->clip[b] = clip;
    if (t->box[b].clip && p) {
        double q[4] = { ht_lu(t->box[b].x - t->box[b].pl), ht_lu(t->box[b].y - t->box[b].pt), ht_lu(t->box[b].x + t->box[b].w + t->box[b].pr),
                        ht_lu(t->box[b].y + t->box[b].h + t->box[b].pb) };
        clip = ht_clip_new(h, clip, mat, q);
        uint32_t round = ht_corners(h, t, b, 1);
        h->hclips[clip - 1].round = round;
    }
    w->kids[b] = clip;
}

/* ---- the entries, in painting order ---- */

static void ht_push(struct js_host *h, const ht_work *w, uint32_t b, uint32_t node, uint32_t text, const double *r, uint32_t round, uint32_t fx) {
    sh_hit e;
    e.node = node;
    e.text = text;
    e.clip = w->clip[b];
    e.fx = fx;
    e.mat = w->mat[b];
    e.round = round;
    for (int k = 0; k < 4; k++) e.r[k] = r[k];
    push(h->hits, e);
}
/* a box's own entry; rows, row groups and columns have none (Chromium's: a point between two cells is the table's) */
static void ht_self(HTP, uint32_t b) {
    uint32_t x = t->box[b].node.index, k = (uint32_t)t->box[b].kind;
    if (!x || x >= h->d->node_len || t->box[b].hidden || k == LAYOUT_BOX_KIND_VIEWPORT || k == LAYOUT_BOX_KIND_ROW || k == LAYOUT_BOX_KIND_ROW_GROUP ||
        k == LAYOUT_BOX_KIND_COLUMN || k == LAYOUT_BOX_KIND_INLINE || !ht_open(h, w, x)) return;
    double r[4] = { ht_lu(t->box[b].x - t->box[b].pl - t->box[b].bl), ht_lu(t->box[b].y - t->box[b].pt - t->box[b].bt),
                    ht_lu(t->box[b].x + t->box[b].w + t->box[b].pr + t->box[b].br), ht_lu(t->box[b].y + t->box[b].h + t->box[b].pb + t->box[b].bb) };
    ht_push(h, w, b, x, 0, r, ht_corners(h, t, b, 0), w->fx[b]);
}
static void ht_group(HTP, uint32_t b);
static void ht_context(HTP, uint32_t b);
/* child is walked with its parent's flow, not whole in a place of its own */
static int ht_flows(const ht_work *w, const layout_tree *t, uint32_t ch) {
    return !(w->how[ch] & (HT_ATOMIC | HT_ITEM | HT_CONTEXT | HT_POSITIONED)) && t->box[ch].float_side == LAYOUT_FLOAT_SIDE_UNFLOATED;
}

/* a line's node x in the inline element e, at any depth */
static int ht_within(const dom_document *d, uint32_t x, uint32_t e) {
    while (x && x != e) x = dom_flat_parent(d, x);
    return x == e;
}
/* where the inline element e of line ln is met, from its first fragment fr there: Chromium has no box for one that draws
   nothing, and finds it from its first fragment's start on the line to its last one's end, as high as its text (one of
   nothing but atomic boxes there: as high as they are) */
static void ht_culled(HTP, uint32_t b, uint32_t fr, uint32_t e, int whole) {
    const dom_document *d = h->d;
    double r[4] = { t->frag[fr].x, t->frag[fr].y, t->frag[fr].x + t->frag[fr].w, t->frag[fr].y + t->frag[fr].h };
    int text = 0;
    for (uint32_t f = fr; f && (whole || f == fr); f = t->frag[f].next) {
        uint32_t x = t->frag[f].node.index;
        double y0 = t->frag[f].y, y1 = t->frag[f].y + t->frag[f].h;
        if (!x || x >= d->node_len || !ht_within(d, x, e)) break;
        r[0] = fmin(r[0], t->frag[f].x);
        r[2] = fmax(r[2], t->frag[f].x + t->frag[f].w);
        if (t->frag[f].kind == LAYOUT_FRAG_KIND_TEXT && !text && dom_flat_parent(d, x) == e) { text = 1; r[1] = y0; r[3] = y1; }
        else if (!text) { r[1] = fmin(r[1], y0); r[3] = fmax(r[3], y1); }
    }
    for (int k = 0; k < 4; k++) r[k] = ht_lu(r[k]);
    ht_push(h, w, b, e, 0, r, 0, w->fx[b]);
}
/* the inline elements about a line's fragment fr, of node x, inside the box that holds the line, outermost first, but those
   met with the fragment before it already (of node had). put 0: whether one of them is positioned (the fragment then comes
   with what is positioned in its context); 1: each where this fragment is; 2: where its part of the line is */
static int ht_inlines(HTP, uint32_t b, uint32_t fr, uint32_t x, uint32_t had, int put) {
    const dom_document *d = h->d;
    vector<uint32_t> up;
    for (uint32_t e = x; e > 1; e = dom_flat_parent(d, e)) {
        if (!sh_is_elem(d, e)) continue;
        if (e >= len(h->vbox) || h->vbox[e] || script_view_has(h, e, CSS_PROP_DISPLAY, "block")) break;
        if (!put) { if (w->out[e]) return 1; continue; }
        if (had && ht_within(d, had, e)) break;
        if (script_view_has(h, e, CSS_PROP_DISPLAY, "inline")) push(up, e);
    }
    for (size_t i = len(up); put && i > 0; i--) {
        uint32_t e = up[i - 1];
        if (script_view_has(h, e, CSS_PROP_VISIBILITY, "visible") && ht_open(h, w, e)) ht_culled(HTA, b, fr, e, put == 2);
    }
    return 0;
}
/* a fragment's entries; had: the node of the one before it on its line, whose inline elements are met already; alone: it
   comes without its line */
static void ht_frag(HTP, uint32_t b, uint32_t fr, uint32_t had, int alone) {
    const dom_document *d = h->d;
    uint32_t x = t->frag[fr].node.index, at = t->frag[fr].atomic, k = (uint32_t)t->frag[fr].kind, fx = w->fx[b];
    if (!x || x >= d->node_len) return;
    if (k == LAYOUT_FRAG_KIND_TEXT || k == LAYOUT_FRAG_KIND_ATOMIC) ht_inlines(HTA, b, fr, dom_flat_parent(d, x), had, alone ? 1 : 2);
    if (k == LAYOUT_FRAG_KIND_ATOMIC) {
        if (at && !(w->how[at] & (HT_CONTEXT | HT_POSITIONED))) ht_group(HTA, at);
        return;
    }
    uint32_t el = k == LAYOUT_FRAG_KIND_TEXT ? dom_flat_parent(d, x) : x;
    if (t->frag[fr].hidden || !el || !sh_is_elem(d, el) || !ht_open(h, w, el)) return;
    if (t->frag[fr].clip) fx = ht_clip_path(h, t, t->frag[fr].clip, fx, w->mat[b]);
    double r[4] = { ht_lu(t->frag[fr].x), ht_lu(t->frag[fr].y), ht_lu(t->frag[fr].x + t->frag[fr].w), ht_lu(t->frag[fr].y + t->frag[fr].h) };
    ht_push(h, w, b, x, k == LAYOUT_FRAG_KIND_TEXT, r, 0, fx);
}
/* the fragment comes with its context's positioned boxes: it is in, or is, a positioned inline element */
static int ht_out(HTP, uint32_t b, uint32_t fr) {
    uint32_t x = t->frag[fr].node.index;
    return w->outs && x && x < h->d->node_len && ht_inlines(HTA, b, fr, x, 0, 0);
}

/* the three passes over a flow: its blocks' boxes; its floats; its lines, atomic boxes, flex and grid items */
static void ht_blocks(HTP, uint32_t b) {
    for (uint32_t ch = t->box[b].first_child; ch; ch = t->box[ch].next) {
        if (!ht_flows(w, t, ch)) continue;
        ht_self(HTA, ch);
        ht_blocks(HTA, ch);
    }
}
static void ht_floats(HTP, uint32_t b) {
    for (uint32_t ch = t->box[b].first_child; ch; ch = t->box[ch].next) {
        if (ht_flows(w, t, ch)) ht_floats(HTA, ch);
        else if (!(w->how[ch] & (HT_ATOMIC | HT_ITEM | HT_CONTEXT | HT_POSITIONED))) ht_group(HTA, ch);
    }
}
/* a line of box b: its line box, which its block answers for (from its first fragment to its last, as high as the line),
   then what is on it */
static void ht_line(HTP, uint32_t b, uint32_t ln) {
    const dom_document *d = h->d;
    uint32_t c = b, x, had = 0;
    while (c && !t->box[c].node.index) c = t->box[c].parent;
    x = c ? t->box[c].node.index : 0;
    if (x && x < d->node_len && sh_is_elem(d, x) && !t->box[b].hidden && ht_open(h, w, x)) {
        double x0 = INFINITY, x1 = -INFINITY, y = t->line[ln].y;
        for (uint32_t fr = t->line[ln].first_frag; fr; fr = t->frag[fr].next) { x0 = fmin(x0, t->frag[fr].x); x1 = fmax(x1, t->frag[fr].x + t->frag[fr].w); }
        double r[4] = { ht_lu(x0), ht_lu(y), ht_lu(x1), ht_lu(y + t->line[ln].h) };
        if (x1 > x0) ht_push(h, w, b, x, 0, r, 0, w->fx[b]);
    }
    for (uint32_t fr = t->line[ln].first_frag; fr; fr = t->frag[fr].next) {
        if (ht_out(HTA, b, fr)) { had = 0; continue; }
        ht_frag(HTA, b, fr, had, 0);
        if (t->frag[fr].kind != LAYOUT_FRAG_KIND_INLINE) had = t->frag[fr].node.index < d->node_len ? t->frag[fr].node.index : 0;
    }
}
static void ht_lines(HTP, uint32_t b) {
    for (uint32_t ln = t->box[b].first_line; ln; ln = t->line[ln].next) ht_line(HTA, b, ln);
    for (uint32_t ch = t->box[b].first_child; ch; ch = t->box[ch].next) {
        if (ht_flows(w, t, ch)) ht_lines(HTA, ch);
        else if ((w->how[ch] & HT_ITEM) && !(w->how[ch] & (HT_CONTEXT | HT_POSITIONED))) ht_group(HTA, ch);
    }
}
/* a box walked whole, but for what is positioned in it: its context's */
static void ht_group(HTP, uint32_t b) {
    if (w->how[b] & HT_GONE) return;
    ht_self(HTA, b);
    ht_blocks(HTA, b);
    ht_floats(HTA, b);
    ht_lines(HTA, b);
}
/* the positioned boxes, parts of positioned inline elements and stacking contexts of b's context, in the tree's order */
static void ht_collect(HTP, uint32_t b, vector<ht_item> *list) {
    int isauto;
    if (w->outs) for (uint32_t ln = t->box[b].first_line; ln; ln = t->line[ln].next)
        for (uint32_t fr = t->line[ln].first_frag; fr; fr = t->frag[fr].next) {
            if (!ht_out(HTA, b, fr)) continue;
            ht_item it;
            uint32_t e = t->frag[fr].node.index;
            while (e > 1 && !w->out[e]) e = dom_flat_parent(h->d, e);
            it.z = (int)script_view_num(h, e, CSS_PROP_Z_INDEX);
            it.seq = (uint32_t)len(*list);
            it.box = b;
            it.frag = fr;
            push(*list, it);
        }
    for (uint32_t ch = t->box[b].first_child; ch; ch = t->box[ch].next) {
        if (w->how[ch] & (HT_CONTEXT | HT_POSITIONED)) {
            ht_item it;
            it.z = ht_z(h, t, ch, &isauto);
            it.seq = (uint32_t)len(*list);
            it.box = ch;
            it.frag = 0;
            push(*list, it);
        }
        if (!(w->how[ch] & HT_CONTEXT)) ht_collect(HTA, ch, list);
    }
}
static int ht_by_z(const void *a, const void *b) {
    const ht_item *x = a, *y = b;
    if (x->z != y->z) return x->z < y->z ? -1 : 1;
    return x->seq < y->seq ? -1 : x->seq > y->seq;
}
/* a stacking context whole */
static void ht_context(HTP, uint32_t b) {
    vector<ht_item> list;
    size_t i = 0;
    if (w->how[b] & HT_GONE) return;
    ht_self(HTA, b);
    ht_collect(HTA, b, &list);
    qsort(data(list), len(list), sizeof(ht_item), ht_by_z);
    for (int pass = 0; pass < 2; pass++) {
        if (pass) {
            ht_blocks(HTA, b);
            ht_floats(HTA, b);
            ht_lines(HTA, b);
        }
        for (; i < len(list) && (pass || list[i].z < 0); i++) {
            ht_item it = list[i];
            if (it.frag) ht_frag(HTA, it.box, it.frag, 0, 1);
            else if (w->how[it.box] & HT_CONTEXT) ht_context(HTA, it.box);
            else ht_group(HTA, it.box);
        }
    }
}

void script_hit_build(struct js_host *h, const layout_tree *t) {
    const dom_document *d = h->d;
    ht_work w;
    memset(&w, 0, sizeof w);
    clear(h->hits);
    clear(h->hclips);
    clear(h->hnums);
    size_t n = (size_t)t->box_len;
    resize(&w.clip, n, 0u);
    resize(&w.kids, n, 0u);
    resize(&w.fx, n, 0u);
    resize(&w.mat, n, 0u);
    resize(&w.fwd, n, 0u);
    resize(&w.how, n, (uint8_t)0);
    resize(&w.out, (size_t)d->node_len, (uint8_t)0);
    w.inert = names_find(d, "inert", 5) != 0;
    for (uint32_t f = 1; f < t->frag_len; f++) {
        if (!t->frag[f].live) continue;
        uint32_t x = t->frag[f].node.index;
        if (t->frag[f].kind == LAYOUT_FRAG_KIND_ATOMIC && t->frag[f].atomic) w.how[t->frag[f].atomic] = HT_ATOMIC;
        if (t->frag[f].kind == LAYOUT_FRAG_KIND_INLINE && x < d->node_len && !script_view_has(h, x, CSS_PROP_POSITION, "static")) { w.out[x] = 1; w.outs = 1; }
    }
    uint32_t top = 1;
    while (top < t->box_len && !(t->box[top].live && t->box[top].kind == LAYOUT_BOX_KIND_VIEWPORT)) top++;
    if (top >= t->box_len) return;
    /* each box after its parent, and after its containing block, which is about it */
    for (uint32_t b = top; b;) {
        ht_place(h, t, &w, b);
        if (t->box[b].first_child) { b = t->box[b].first_child; continue; }
        while (b && b != top && !t->box[b].next) b = t->box[b].parent;
        b = b && b != top ? t->box[b].next : 0;
    }
    ht_context(h, t, &w, top);
}

/* ---- a point ---- */

/* the pixel at a point as an entry's own plane has it: its corners in turn, the point; square: its sides along the axes */
typedef struct ht_at { double q[8], x, y; int square; } ht_at;

static int ht_map(const struct js_host *h, uint32_t mat, double x, double y, ht_at *a) {
    double px[5] = { x, x + 1, x + 1, x, x }, py[5] = { y, y, y + 1, y + 1, y };
    a->square = 1;
    for (int c = 0; mat && c < 5; c++) {
        double k[9];
        for (int i = 0; i < 9; i++) k[i] = h->hnums[mat - 1 + (uint32_t)i];
        double z = k[6] * px[c] + k[7] * py[c] + k[8], u = (k[0] * px[c] + k[1] * py[c] + k[2]) / z, v = (k[3] * px[c] + k[4] * py[c] + k[5]) / z;
        if (!(z > 0)) return 0;
        px[c] = u;
        py[c] = v;
    }
    for (int c = 0; c < 4; c++) { a->q[2 * c] = px[c]; a->q[2 * c + 1] = py[c]; }
    a->x = px[4];
    a->y = py[4];
    if (mat) {
        double e = 1e-6;
        a->square = (fabs(py[0] - py[1]) < e && fabs(px[1] - px[2]) < e && fabs(py[2] - py[3]) < e) ||
                    (fabs(px[0] - px[1]) < e && fabs(py[1] - py[2]) < e && fabs(px[2] - px[3]) < e);
    }
    return 1;
}
/* the quad meets a rectangle (x0, y0, x1, y1): their extents overlap, and no side of the quad has it all outside */
static int ht_meets(const ht_at *a, double x0, double y0, double x1, double y1) {
    double lx = a->q[0], hx = lx, ly = a->q[1], hy = ly;
    for (int c = 1; c < 4; c++) {
        lx = fmin(lx, a->q[2 * c]);
        hx = fmax(hx, a->q[2 * c]);
        ly = fmin(ly, a->q[2 * c + 1]);
        hy = fmax(hy, a->q[2 * c + 1]);
    }
    /* a point alone (a clip-path's test) is inside; a pixel overlaps */
    if (lx == hx ? !(lx >= x0 && lx < x1) : !(lx < x1 && hx > x0)) return 0;
    if (ly == hy ? !(ly >= y0 && ly < y1) : !(ly < y1 && hy > y0)) return 0;
    double cx[4] = { x0, x1, x1, x0 }, cy[4] = { y0, y0, y1, y1 };
    for (int s = 0; !a->square && s < 4; s++) {
        int e = (s + 1) % 4, o = (s + 2) % 4, out = 1;
        double dx = a->q[2 * e] - a->q[2 * s], dy = a->q[2 * e + 1] - a->q[2 * s + 1];
        double in = dx * (a->q[2 * o + 1] - a->q[2 * s + 1]) - dy * (a->q[2 * o] - a->q[2 * s]);
        for (int c = 0; c < 4 && out; c++) {
            double v = dx * (cy[c] - a->q[2 * s + 1]) - dy * (cx[c] - a->q[2 * s]);
            if (in > 0 ? v > 0 : v < 0) out = 0;
        }
        if (out) return 0;
    }
    return 1;
}
/* the quad meets the ellipse about (cx, cy) of radii rx and ry */
static int ht_meets_round(const ht_at *a, double cx, double cy, double rx, double ry) {
    double x[4], y[4];
    int left = 0, right = 0;
    for (int c = 0; c < 4; c++) { x[c] = (a->q[2 * c] - cx) / rx; y[c] = (a->q[2 * c + 1] - cy) / ry; }
    for (int s = 0; s < 4; s++) {
        int e = (s + 1) % 4;
        double dx = x[e] - x[s], dy = y[e] - y[s], l = dx * dx + dy * dy, k = l > 0 ? -(x[s] * dx + y[s] * dy) / l : 0;
        k = fmin(1, fmax(0, k));
        double nx = x[s] + k * dx, ny = y[s] + k * dy, side = dx * -y[s] - dy * -x[s];
        if (nx * nx + ny * ny <= 1) return 1;
        if (side > 0) left++;
        if (side < 0) right++;
    }
    return left == 4 || right == 4;
}
static int ht_in(const struct js_host *h, const ht_at *a, const double *r, uint32_t round) {
    if (!ht_meets(a, r[0], r[1], r[2], r[3])) return 0;
    for (int k = 0; round && k < 4; k++) {
        double rx = h->hnums[round - 1 + (uint32_t)k], ry = h->hnums[round + 3 + (uint32_t)k];
        if (rx <= 0 || ry <= 0) continue;
        double cx = k == 0 || k == 3 ? r[0] + rx : r[2] - rx, cy = k < 2 ? r[1] + ry : r[3] - ry;
        if (ht_meets(a, fmin(cx, cx + (k == 0 || k == 3 ? -rx : rx)), fmin(cy, cy + (k < 2 ? -ry : ry)), fmax(cx, cx + (k == 0 || k == 3 ? -rx : rx)),
                     fmax(cy, cy + (k < 2 ? -ry : ry))) && !ht_meets_round(a, cx, cy, rx, ry)) return 0;
    }
    return 1;
}
/* how often a side from (ax, ay) to (bx, by) winds about (x, y); HT_ON when the point is on it */
#define HT_ON 0x100000
static int ht_side(double ax, double ay, double bx, double by, double x, double y) {
    if (x >= fmin(ax, bx) && x <= fmax(ax, bx) && y >= fmin(ay, by) && y <= fmax(ay, by) &&
        fabs((bx - ax) * (y - ay) - (by - ay) * (x - ax)) <= 1e-9 * (fabs(bx - ax) + fabs(by - ay))) return HT_ON;
    if ((ay <= y) == (by <= y)) return 0;
    double at = ax + (y - ay) * (bx - ax) / (by - ay);
    return at > x ? (by > ay ? 1 : -1) : 0;
}
/* a point in a clip-path's path, or on its edge: hnums from its rule on, its numbers' count before */
static int ht_in_path(const struct js_host *h, uint32_t path, double x, double y) {
    uint32_t i = path, end = path + (uint32_t)h->hnums[path - 2];
    int winds = 0, evenodd = h->hnums[path - 1] != 0;
    double sx = 0, sy = 0, cx = 0, cy = 0;
    while (i < end) {
        int c = (int)h->hnums[i++];
        if (c == 'M') {
            winds += ht_side(cx, cy, sx, sy, x, y);
            sx = cx = h->hnums[i];
            sy = cy = h->hnums[i + 1];
            i += 2;
        } else if (c == 'L') {
            double bx = h->hnums[i], by = h->hnums[i + 1];
            winds += ht_side(cx, cy, bx, by, x, y);
            cx = bx;
            cy = by;
            i += 2;
        } else if (c == 'C') {
            double p[6], ax = cx, ay = cy;
            for (int k = 0; k < 6; k++) p[k] = h->hnums[i + (uint32_t)k];
            for (int s = 1; s <= 32; s++) {
                double u = s / 32.0, v = 1 - u;
                double bx = v * v * v * ax + 3 * v * v * u * p[0] + 3 * v * u * u * p[2] + u * u * u * p[4];
                double by = v * v * v * ay + 3 * v * v * u * p[1] + 3 * v * u * u * p[3] + u * u * u * p[5];
                winds += ht_side(cx, cy, bx, by, x, y);
                cx = bx;
                cy = by;
            }
            i += 6;
        } else {
            winds += ht_side(cx, cy, sx, sy, x, y);
            cx = sx;
            cy = sy;
        }
    }
    winds += ht_side(cx, cy, sx, sy, x, y);
    /* once on a side it is far past any winding */
    return winds > HT_ON / 2 || (evenodd ? winds & 1 : winds != 0);
}
/* the point is inside each clip from c out */
static int ht_unclipped(const struct js_host *h, uint32_t c, double x, double y) {
    for (; c; c = h->hclips[c - 1].up) {
        sh_hclip k = h->hclips[c - 1];
        ht_at a;
        if (!ht_map(h, k.mat, x, y, &a)) return 0;
        if (k.path > 1) { if (!ht_in_path(h, k.path, a.x, a.y)) return 0; continue; }
        if (k.path) {
            for (int q = 0; q < 4; q++) { a.q[2 * q] = a.x; a.q[2 * q + 1] = a.y; }
            a.square = 1;
        }
        if (!ht_in(h, &a, k.r, k.round)) return 0;
    }
    return 1;
}
/* what the point (x, y) of the viewport meets, from the top: the first alone, or each (NODEs; a text's entry its text) */
static void ht_find(struct js_host *h, double x, double y, int all, vector<uint32_t> *out) {
    vector<uint8_t> seen;
    uint32_t mat = ~0u;
    ht_at a;
    int there = 0;
    if (!h->hit_on) { h->hit_on = 1; h->view_ok = 0; }
    script_view_update(h);
    if (!(round(x) >= 0 && round(x) < h->view_w && round(y) >= 0 && round(y) < h->view_h)) return;
    if (all) resize(&seen, (size_t)h->d->node_len, (uint8_t)0);
    for (size_t i = len(h->hits); i > 0; i--) {
        sh_hit e = h->hits[i - 1];
        if (all && (e.text || seen[e.node])) continue;
        if (e.mat != mat) { mat = e.mat; there = ht_map(h, mat, x, y, &a); }
        if (!there || !ht_in(h, &a, e.r, e.round) || !ht_unclipped(h, e.clip, x, y) || !ht_unclipped(h, e.fx, x, y)) continue;
        push(*out, e.node);
        if (!all) return;
        seen[e.node] = 1;
    }
}
/* the element a NODE that was met stands for: a text's parent, or the host of the shadow root it is in */
static uint32_t ht_element(const dom_document *d, uint32_t x) {
    if (x && !sh_is_elem(d, x)) {
        x = d->node[x].parent;
        if (x && d->node[x].kind == DOM_NODE_KIND_FRAGMENT) x = d->node[x].host;
    }
    return x && sh_is_elem(d, x) ? x : 0;
}
uint32_t script_hit_element(struct js_host *h, double x, double y) {
    vector<uint32_t> found;
    ht_find(h, x, y, 0, &found);
    return len(found) ? ht_element(h->d, found[0]) : 0;
}

jv script_hit_call(js_vm *vm, uint32_t m, uint32_t o, uint32_t args, uint32_t argc) {
    struct js_host *h = vm->host;
    double p[2];
    vector<uint32_t> found;
    int all = m == Document_elementsFromPoint || m == ShadowRoot_elementsFromPoint;
    for (uint32_t i = 0; i < 2; i++) {
        p[i] = js_to_number(vm, js_arg(vm, args, argc, i));
        if (vm->throwing) return JV_HOLE;
        if (!isfinite(p[i])) return idl_throw(vm, "The provided double value is non-finite.");
    }
    uint32_t scope = sh_node(vm, jv_obj(o), 1), list = all ? js_array_new(vm, 0) : 0, last = 0;
    if (!scope) return JV_HOLE;
    int inside = round(p[0]) >= 0 && round(p[0]) < h->view_w && round(p[1]) >= 0 && round(p[1]) < h->view_h;
    if (inside) ht_find(h, p[0], p[1], all, &found);
    uint32_t root = sh_elem_child(h->d, 1, 0);
    if (!all) {
        uint32_t x = len(found) ? ht_element(h->d, found[0]) : 0;
        if (!x && inside) x = root;
        return x ? sh_wrap(vm, script_retarget(h->d, x, scope)) : JV_NULL;
    }
    for (size_t i = 0; i < len(found); i++) {
        uint32_t x = script_retarget(h->d, ht_element(h->d, found[i]), scope);
        if (!x || x == last) continue;
        js_array_push(vm, list, sh_wrap(vm, x));
        last = x;
    }
    if (inside && root && last != root) js_array_push(vm, list, sh_wrap(vm, root));
    return jv_obj(list);
}
