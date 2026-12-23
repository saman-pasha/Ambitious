/* src/layout/floats.c -- the room beside floats (src/layout/floats.h says what of CSS it reckons, and how) */
#include "floats.h"

/* the floats that reach below y, those of them that begin at or above tp: the edges they leave, *l and *r; the highest top
   of the others, *next (LAY_FAR none) */
static void lay_opp_scan(const lay_flt *fl, size_t n, double y, double tp, double *l, double *r, double *next) {
    *l = -LAY_FAR;
    *r = LAY_FAR;
    *next = LAY_FAR;
    for (size_t k = 0; k < n; k++) {
        if (fl[k].h <= 0 || fl[k].y + fl[k].h <= y + LAY_NEAR) continue;
        if (fl[k].y > tp + LAY_NEAR) { if (fl[k].y < *next) *next = fl[k].y; }
        else if (fl[k].side == 1) { if (fl[k].x + fl[k].w > *l) *l = fl[k].x + fl[k].w; }
        else if (fl[k].x < *r) *r = fl[k].x;
    }
}
/* the opportunity from y down as the floats that begin at or above tp leave it, as deep as the next that narrows it; 0
   where they leave none (one of no width is one) */
static int lay_opp_at(const lay_flt *fl, size_t n, double y, double tp, lay_opp *o) {
    double l, r, next;
    lay_opp_scan(fl, n, y, tp, &l, &r, &next);
    if (r < l - LAY_NEAR) return 0;
    while (next < LAY_FAR) {
        double l2, r2, n2;
        lay_opp_scan(fl, n, y, next, &l2, &r2, &n2);
        if (l2 > l || r2 < r) break;
        next = n2;
    }
    o->l = l;
    o->r = r;
    o->y = y;
    o->end = next;
    return 1;
}
/* the first at a float's bottom below y */
static int lay_opp_below(const lay_flt *fl, size_t n, double y, lay_opp *o) {
    for (;;) {
        double b = LAY_FAR;
        for (size_t k = 0; k < n; k++) {
            double e = fl[k].y + fl[k].h;
            if (fl[k].h > 0 && e > y + LAY_NEAR && e < b) b = e;
        }
        if (b >= LAY_FAR) return 0;
        if (lay_opp_at(fl, n, b, b, o)) return 1;
        y = b;
    }
}
int lay_opp_first(const lay_flt *fl, size_t n, double y, lay_opp *o) {
    return lay_opp_at(fl, n, y, y, o) || lay_opp_below(fl, n, y, o);
}
int lay_opp_next(const lay_flt *fl, size_t n, lay_opp *o) {
    double y = o->y;
    if (o->end < LAY_FAR && lay_opp_at(fl, n, y, o->end, o)) return 1;
    return lay_opp_below(fl, n, y, o);
}

/* o's edges in the container */
static double lay_side_l(const lay_side *s, const lay_opp *o) { return o->l > s->x0 ? o->l : s->x0; }
static double lay_side_r(const lay_side *s, const lay_opp *o) {
    double l = lay_side_l(s, o), r = o->r < s->x0 + s->w ? o->r : s->x0 + s->w;
    return r > l ? r : l;
}
int lay_side_room(const lay_side *s, const lay_opp *o, double *a, double *size, double *av) {
    double l = lay_side_l(s, o), r = lay_side_r(s, o), b = r - s->mr;
    int open = l <= s->x0 + LAY_NEAR && r >= s->x0 + s->w - LAY_NEAR;
    *a = l + s->ml;
    if (!open) {
        /* beside a float a margin is had from the container's edge, not from the float's; a negative one counts for
           nothing there */
        double a1 = s->x0 + (s->ml > 0 ? s->ml : 0), b1 = s->x0 + s->w - (s->mr > 0 ? s->mr : 0);
        *a = a1 > l ? a1 : l;
        b = b1 < r ? b1 : r;
    }
    *size = b > *a ? b - *a : 0;
    *av = *size + s->ml + s->mr;
    if (*av < 0) *av = 0;
    return open;
}
double lay_side_at(const lay_side *s, double a, double size, double bw) {
    double rest = size - bw;
    if (s->la && s->ra) return a + (rest > 0 ? rest / 2 : s->rtl ? rest : 0);
    if (s->la) return a + rest;
    return a + (s->ra || !s->rtl ? 0 : rest);
}
int lay_side_fits(const lay_side *s, const lay_opp *o, int open, double x, double bw, double bh) {
    if (bh > o->end - o->y + LAY_NEAR) return 0;
    double l = lay_side_l(s, o), r = lay_side_r(s, o);
    return open || (bw <= r - l + LAY_NEAR && x + bw <= r + LAY_NEAR);
}
