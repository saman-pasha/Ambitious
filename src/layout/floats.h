/* src/layout/floats.h -- the room floats leave beside them (CSS 2.1, 9.5), as Blink's exclusion space has it: the layout
   opportunities at or below a height, and the place of a box that makes a formatting context of its own in one. Arithmetic
   alone: src/layout/layout.c lays the boxes out (lay_fw_beside). Held to Chromium 159 on 454 boxes beside floats, of either
   direction (PLAN.md 12be); tests/pages/floatbeside.html keeps what they taught */
#ifndef AMB_LAYOUT_FLOATS_H
#define AMB_LAYOUT_FLOATS_H
#include <stddef.h>

/* a float's margin box, in its block formatting context's coordinates, and its side (FL_LEFT, FL_RIGHT: 1, 2) */
typedef struct lay_flt { double x, y, w, h; int side; } lay_flt;

/* a side or an end nothing bounds */
#define LAY_FAR 1e9
/* two places are one within this: a sum's rounding (a LayoutUnit is a 64th of a px) */
#define LAY_NEAR 0.001

/* a layout opportunity: the rectangle from y down to end, between l and r, no float is in */
typedef struct lay_opp { double l, r, y, end; } lay_opp;

/* the first opportunity of the n floats fl at or below y, into o; and the one after o: narrower and deeper at the same
   height, else at the next float's bottom. 0 when there is no other: the last is below every float, unbounded */
int lay_opp_first(const lay_flt *fl, size_t n, double y, lay_opp *o);
int lay_opp_next(const lay_flt *fl, size_t n, lay_opp *o);

/* a box beside floats: its container's content box (its left edge x0, its width w), its own margins (ml, mr; auto ones 0,
   and la, ra), whether the container runs right to left */
typedef struct lay_side { double x0, w, ml, mr; int la, ra, rtl; } lay_side;

/* the room o leaves its border box: from *a, *size wide; *av the width its automatic one fills, its margins off that. 1
   when no float narrows it there: it is laid out as in the whole container */
int lay_side_room(const lay_side *s, const lay_opp *o, double *a, double *size, double *av);
/* its border box's left edge there, bw wide */
double lay_side_at(const lay_side *s, double a, double size, double bw);
/* whether a border box bw wide and bh high, its left edge at x, goes in o; open: no float narrows it (lay_side_room's) */
int lay_side_fits(const lay_side *s, const lay_opp *o, int open, double x, double bw, double bh);

#endif
