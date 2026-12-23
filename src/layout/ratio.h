/* src/layout/ratio.h -- a box's size through its aspect ratio (CSS Sizing 4, 4; CSS 2.1, 10.3.2, 10.4, 10.6.2 and 10.7),
   as Blink reckons it: every size a border box's, a size taken through the ratio a LayoutUnit (a 64th of a px) rounded
   down. Arithmetic alone: src/layout/layout.c resolves the lengths (lay_sizes_of) and lays the boxes out. Held to
   Chromium 159 on random pages of each kind of box (PLAN.md 12be); tests/pages/ratio-*.html keep what they taught */
#ifndef AMB_LAYOUT_RATIO_H
#define AMB_LAYOUT_RATIO_H

/* a maximum there is none of */
#define LAY_NOMAX 1e9

/* a box's sizes as its style gives them, resolved: its ratio (rw 0: none; rbb: the border box's, a ratio without auto
   under box-sizing: border-box, else the content box's), its padding's and border's sums along its inline and its block
   axis, its inline and block sizes (-1 where auto, its content's, or a percentage of nothing definite) and their limits
   (a minimum its edges at least; no maximum LAY_NOMAX); leg, what of be is its legend's room (a fieldset's), which its
   ratio's height is no taller for. mina, minha: min-width, min-height are auto */
typedef struct lay_sizes {
    double rw, rh, ie, be, w, h, minw, maxw, minh, maxh, leg;
    int rbb, mina, minha;
} lay_sizes;

/* v held within its limits, the minimum winning */
double lay_hold_w(const lay_sizes *z, double v);
double lay_hold_h(const lay_sizes *z, double v);
/* the inline size the ratio makes of the block size b, and the block size it makes of the inline size i */
double lay_ratio_w(const lay_sizes *z, double b);
double lay_ratio_h(const lay_sizes *z, double i);
/* the limits of an automatic inline size: its own and, through the ratio, the block size's (CSS Sizing 4, 4.4) */
void lay_ratio_limits(const lay_sizes *z, double *mn, double *mx);

/* a replaced element's size (CSS 2.1, 10.3.2 and 10.6.2; the table of 10.4 as Blink solves it): its natural content
   size nw x nh, or the inline size fill it takes where it has a ratio and no natural size (nw below 0). 1 where a
   maximum held its inline size, 2 where a minimum did, else 0 */
int lay_replaced_fit(const lay_sizes *z, double nw, double nh, double fill, double *w, double *h);

/* the inline size of a box that is not replaced, its declared one auto or its content's: lo and hi its min- and max-content
   sizes, avail what it may fill, which it does (fills), or shrinks to; amin its automatic minimum's content size where
   its block size is definite (-1 for none: a scroll container) */
double lay_auto_w(const lay_sizes *z, double lo, double hi, double amin, double avail, int fills);
/* its block size of the inline size w: -1 where it is its content's. A definite one (z->h), or the ratio's; content its
   content's block size (its edges with it), which is the ratio's automatic minimum (CSS Sizing 4, 4.3), or -1 */
double lay_auto_h(const lay_sizes *z, double w, double content);

#endif
