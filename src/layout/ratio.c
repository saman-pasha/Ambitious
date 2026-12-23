/* src/layout/ratio.c -- sizes through an aspect ratio (src/layout/ratio.h says what of CSS it reckons, and how) */
#include <math.h>
#include "ratio.h"

/* a LayoutUnit of v: rounded down, an exact one's float error forgiven */
static double lay_floor64(double v) { return floor(v * 64 + 1e-7) / 64; }
static double lay_least(double a, double b) { return a < b ? a : b; }
static double lay_most(double a, double b) { return a > b ? a : b; }

double lay_hold_w(const lay_sizes *z, double v) { return lay_most(lay_least(v, z->maxw), z->minw); }
double lay_hold_h(const lay_sizes *z, double v) { return lay_most(lay_least(v, z->maxh), z->minh); }

double lay_ratio_w(const lay_sizes *z, double b) {
    if (z->rbb) return lay_most(z->ie, lay_floor64(b * z->rw / z->rh));
    return lay_floor64(lay_most(b - z->be, 0) * z->rw / z->rh) + z->ie;
}
double lay_ratio_h(const lay_sizes *z, double i) {
    if (z->rbb) return lay_most(z->be, lay_floor64(i * z->rh / z->rw));
    return lay_floor64(lay_most(i - z->ie, 0) * z->rh / z->rw) + z->be - z->leg;
}

void lay_ratio_limits(const lay_sizes *z, double *mn, double *mx) {
    *mn = z->minw;
    *mx = z->maxw;
    if (z->rw > 0) {
        double tmn = z->minh > z->be || z->rbb ? lay_ratio_w(z, z->minh) : 0, tmx = z->maxh < LAY_NOMAX ? lay_ratio_w(z, z->maxh) : LAY_NOMAX;
        if (tmx < tmn) tmx = tmn;
        *mn = lay_most(*mn, lay_least(tmn, *mx));
        *mx = lay_least(*mx, tmx);
    }
    if (*mx < *mn) *mx = *mn;
}

int lay_replaced_fit(const lay_sizes *z, double nw, double nh, double fill, double *w, double *h) {
    double wd = z->w >= 0 ? lay_hold_w(z, z->w) : -1, hd = z->h >= 0 ? lay_hold_h(z, z->h) : -1, from = z->w;
    if (wd >= 0) {
        *w = wd;
        *h = hd >= 0 ? hd : lay_hold_h(z, z->rw > 0 ? lay_ratio_h(z, wd) : (nh >= 0 ? nh : 150) + z->be);
    } else if (z->rw <= 0) {
        /* no ratio: each its natural size, 300 x 150 without one */
        from = (nw >= 0 ? nw : 300) + z->ie;
        *w = lay_hold_w(z, from);
        *h = hd >= 0 ? hd : lay_hold_h(z, (nh >= 0 ? nh : 150) + z->be);
    } else if (hd >= 0) {
        from = lay_ratio_w(z, hd);
        *w = lay_hold_w(z, from);
        *h = hd;
    } else {
        /* both auto: the natural inline size held, the block size of it held, and the inline size of that */
        from = nw >= 0 ? nw + z->ie : lay_most(fill, z->ie);
        *w = lay_hold_w(z, from);
        *h = lay_hold_h(z, lay_ratio_h(z, *w));
        *w = lay_hold_w(z, lay_ratio_w(z, *h));
    }
    return *w < from - 0.02 ? 1 : *w > from + 0.02 ? 2 : 0;
}

double lay_auto_w(const lay_sizes *z, double lo, double hi, double amin, double avail, int fills) {
    double mn, mx, w;
    lay_ratio_limits(z, &mn, &mx);
    if (z->rw > 0 && z->h >= 0) {
        w = lay_ratio_w(z, lay_hold_h(z, z->h));
        if (amin >= 0) mn = lay_most(mn, lay_least(amin, z->maxw));
        if (mx < mn) mx = mn;
    } else if (fills) w = lay_most(avail, z->ie);
    else {
        /* shrunk to fit: its content sizes held to what the block size's limits make of them */
        if (z->rw > 0) { lo = lay_most(lay_least(lo, mx), mn); hi = lay_most(lay_least(hi, mx), mn); }
        w = lay_least(lay_most(avail, lo), hi);
    }
    return lay_most(lay_least(w, mx), mn);
}

double lay_auto_h(const lay_sizes *z, double w, double content) {
    if (z->h >= 0) return lay_hold_h(z, z->h);
    if (z->rw <= 0) return -1;
    double h = lay_hold_h(z, lay_ratio_h(z, w));
    if (z->minha && content >= 0) h = lay_most(h, lay_least(content, lay_most(z->maxh, z->minh)));
    return h;
}
