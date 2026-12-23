/* src/layout/tablerows.c -- the heights of a table's rows and row groups (src/layout/tablerows.h says what of CSS they are,
   and whose) */
#include "tablerows.h"

lay_lu lay_lu_f(float v) { return (lay_lu)(v * 64.0f); }
lay_lu lay_lu_d(double v) { return (lay_lu)(v * 64.0); }
float lay_lu_fl(lay_lu u) { return (float)u / 64.0f; }
lay_lu lay_lu_muldiv(lay_lu a, lay_lu b, lay_lu c) { return c ? a * b / c : 0; }
lay_lu lay_lu_pct(float p, lay_lu u) { return lay_lu_f(p * lay_lu_fl(u) / 100.0f); }

/* ---- a group's rows ---- */

/* what row r lacks of its percentage of basis */
static lay_lu lay_trow_lack(const lay_trow *r, lay_lu basis) {
    if (basis < 0 || r->pct <= 0) return 0;
    lay_lu d = lay_lu_pct(r->pct, basis) - r->h;
    return d > 0 ? d : 0;
}

/* what a row is as a height is shared out: one a cell spanning rows begins in, past the first of a rowspan's; one of a
   height nothing constrains; one of none, and such a one nothing constrains; one of a height */
#define TR_SPAN 1
#define TR_FREE 2
#define TR_EMPTY 4
#define TR_FREE_EMPTY 8
#define TR_FULL 16

/* dist shared among those of the n rows from r0 that are kind, in proportion to their heights (sum their sum; 0: in equal
   parts), the last of them taking what the truncations leave */
static void lay_trows_share(lay_trow *rows, uint32_t r0, uint32_t n, int kind, lay_lu dist, lay_lu sum) {
    lay_lu rest = dist, count = 0;
    uint32_t last = r0;
    for (uint32_t i = r0; i < r0 + n; i++) if (rows[i].kind & kind) { last = i; count++; }
    if (!count) return;
    for (uint32_t i = r0; i < r0 + n; i++) {
        if (!(rows[i].kind & kind)) continue;
        lay_lu delta = sum ? lay_lu_muldiv(dist, rows[i].h, sum) : dist / count;
        rows[i].h += delta;
        rest -= delta;
    }
    rows[last].h += rest;
    if (rows[last].h < 0) rows[last].h = 0;
}
/* the rows' percentages of basis, as much of what they lack (lack in all) as give comes to; the row that takes the
   truncations' rest is the last that lacks any */
static void lay_trows_pct(lay_trow *rows, uint32_t r0, uint32_t n, lay_lu basis, lay_lu give, lay_lu lack) {
    lay_lu rest = give;
    uint32_t last = r0;
    for (uint32_t i = r0; i < r0 + n; i++) {
        lay_lu d = lay_trow_lack(&rows[i], basis);
        if (!d) continue;
        lay_lu delta = lay_lu_muldiv(give, d, lack);
        rows[i].h += delta;
        rest -= delta;
        last = i;
    }
    rows[last].h += rest;
}
void lay_trows_grow(lay_trow *rows, uint32_t r0, uint32_t n, lay_lu want, int rowspan, lay_lu vs, lay_lu basis) {
    if (!n) return;
    lay_lu total = 0, free_total = 0, lack = 0;
    uint32_t nspan = 0, nfree = 0, nempty = 0, nfree_empty = 0, nheld = 0;
    for (uint32_t i = r0; i < r0 + n; i++) {
        lay_lu d = lay_trow_lack(&rows[i], basis);
        /* a percentage constrains a row where it has something to be of */
        int held = rows[i].constrained && (rows[i].pct < 0 || basis >= 0), kind = 0;
        if (rowspan && i != r0 && rows[i].rspan_start) { kind |= TR_SPAN; nspan++; }
        if (!rows[i].h && !d) {
            kind |= TR_EMPTY;
            nempty++;
            if (!held) { kind |= TR_FREE_EMPTY; nfree_empty++; }
        } else {
            kind |= TR_FULL;
            if (held) nheld++;
            else { kind |= TR_FREE; nfree++; free_total += rows[i].h; }
        }
        rows[i].kind = (uint8_t)kind;
        total += rows[i].h;
        lack += d;
    }
    lay_lu dist = want - vs * (lay_lu)(n - 1) - total;
    if (dist <= 0) return;
    if (lack) {
        lay_lu give = lack < dist ? lack : dist;
        lay_trows_pct(rows, r0, n, basis, give, lack);
        total += give;
        dist -= give;
    }
    /* a rowspan's share: to the rows a cell spanning rows begins in, but its first; then to those of a height nothing
       constrains; the empty ones where all others are constrained (a rowspan's: where all are empty, the last); else all */
    if (nspan) lay_trows_share(rows, r0, n, TR_SPAN, dist, 0);
    else if (nfree) lay_trows_share(rows, r0, n, TR_FREE, dist, free_total);
    else if (rowspan && nempty == n) rows[r0 + n - 1].h += dist;
    else if (!rowspan && nempty && nempty + nheld == n) lay_trows_share(rows, r0, n, nfree_empty ? TR_FREE_EMPTY : TR_EMPTY, dist, 0);
    else lay_trows_share(rows, r0, n, TR_FULL, dist, total);
}

/* the cell a comes before b: one inside another's rows before it, the taller of two of the same rows, else the lower */
static int lay_trspan_before(const lay_trspan *a, const lay_trspan *b) {
    if (a->row == b->row && a->n == b->n) return a->min > b->min;
    if (a->row >= b->row && a->row + a->n <= b->row + b->n) return 1;
    if (b->row >= a->row && b->row + b->n <= a->row + a->n) return 0;
    return a->row < b->row;
}
void lay_trspans_grow(lay_trspan *sp, size_t n, lay_trow *rows, lay_lu vs) {
    for (size_t k = 1; k < n; k++) {
        lay_trspan x = sp[k];
        size_t q = k;
        while (q > 0 && lay_trspan_before(&x, &sp[q - 1])) { sp[q] = sp[q - 1]; q--; }
        sp[q] = x;
    }
    for (size_t k = 0; k < n; k++) lay_trows_grow(rows, sp[k].row, sp[k].n, sp[k].min, 1, vs, -1);
}

/* ---- the row groups ---- */

/* a group's rows' heights and the spacing between them */
static lay_lu lay_tsec_rows(const lay_tsec *sg, const lay_trow *rows, lay_lu vs) {
    lay_lu sum = sg->nrows > 1 ? vs * (lay_lu)(sg->nrows - 1) : 0;
    for (uint32_t r = sg->row0; r < sg->row0 + sg->nrows; r++) sum += rows[r].h;
    return sum;
}
void lay_tsecs_sum(lay_tsec *secs, size_t n, const lay_trow *rows, lay_lu vs) {
    for (size_t k = 0; k < n; k++) secs[k].h = lay_tsec_rows(&secs[k], rows, vs);
}
void lay_tsec_size(lay_tsec *sg, lay_trow *rows, lay_lu h, lay_lu vs) {
    float left = 100.0f;
    for (uint32_t r = sg->row0; r < sg->row0 + sg->nrows; r++) {
        if (rows[r].pct < 0) continue;
        if (rows[r].pct > left) rows[r].pct = left;
        left -= rows[r].pct;
    }
    if (h <= sg->h) return;
    lay_trows_grow(rows, sg->row0, sg->nrows, h, 0, vs, h);
    sg->h = h;
}
lay_lu lay_tsecs_total(const lay_tsec *secs, size_t n, const lay_trow *rows, lay_lu vs) {
    lay_lu sum = 0;
    for (size_t k = 0; k < n; k++) sum += secs[k].nrows ? vs + lay_tsec_rows(&secs[k], rows, vs) : secs[k].h;
    return n ? sum + vs : 0;
}

/* a group's height of its percentage of avail, no less than it has */
static lay_lu lay_tsec_guess(const lay_tsec *sg, lay_lu avail) {
    lay_lu g = sg->pct >= 0 ? lay_lu_pct(sg->pct, avail) : 0;
    return g > sg->h ? g : sg->h;
}
/* a group takes part in the round of what the percentages leave: the bodies (where there are any), those of an automatic
   height (0), else those of a length (1), else those of a percentage (2) */
static int lay_tsec_in(const lay_tsec *sg, int bodies, int round) {
    return (!bodies || sg->body) && (sg->pct >= 0 ? 2 : sg->constrained ? 1 : 0) == round;
}
int lay_tsecs_grow(lay_tsec *secs, size_t n, lay_trow *rows, lay_lu height, lay_lu vs) {
    lay_lu avail = height - (lay_lu)(n + 1) * vs, sum = 0, guess = 0;
    int bodies = 0;
    if (avail < 0) avail = 0;
    for (size_t k = 0; k < n; k++) { sum += secs[k].h; guess += lay_tsec_guess(&secs[k], avail); if (secs[k].body) bodies = 1; }
    if (!n || avail <= sum) return 0;
    /* the percentages first */
    lay_lu give = (guess < avail ? guess : avail) - sum, lack = guess - sum, rest = give;
    size_t last = n;
    for (size_t k = 0; k < n && lack; k++) {
        lay_lu d = lay_tsec_guess(&secs[k], avail) - secs[k].h;
        if (!d) continue;
        lay_lu delta = lay_lu_muldiv(give, d, lack);
        secs[k].h += delta;
        rest -= delta;
        last = k;
    }
    if (last < n) secs[last].h += rest;
    /* then the rest, in proportion to what each has; among percentages that no group lacked anything of, in equal parts */
    lay_lu dist = avail - sum - give;
    for (int round = 0; round < 3 && dist > 0; round++) {
        lay_lu has = 0, count = 0;
        last = n;
        for (size_t k = 0; k < n; k++) if (lay_tsec_in(&secs[k], bodies, round)) { has += secs[k].h; count++; last = k; }
        if (last == n) continue;
        if (round == 2 && !lack) has = 0;
        rest = dist;
        for (size_t k = 0; k < n; k++) {
            if (!lay_tsec_in(&secs[k], bodies, round)) continue;
            lay_lu delta = has ? lay_lu_muldiv(dist, secs[k].h, has) : dist / count;
            secs[k].h += delta;
            rest -= delta;
        }
        secs[last].h += rest;
        break;
    }
    for (size_t k = 0; k < n; k++) lay_trows_grow(rows, secs[k].row0, secs[k].nrows, secs[k].h, 0, vs, secs[k].h);
    return 1;
}

lay_lu lay_tsecs_place(lay_tsec *secs, size_t n, lay_trow *rows, lay_lu vs) {
    lay_lu y = 0;
    for (size_t k = 0; k < n; k++) {
        uint32_t r0 = secs[k].row0, r1 = r0 + secs[k].nrows;
        lay_lu ry = 0;
        int shown = 0;
        if (secs[k].nrows) y += vs;
        secs[k].y = y;
        for (uint32_t r = r0; r < r1; r++) {
            if (rows[r].gone) rows[r].h = 0;
            else if (shown++) ry += vs;
            rows[r].y = ry;
            ry += rows[r].h;
        }
        if (secs[k].nrows) secs[k].h = ry;
        y += secs[k].h;
    }
    return n ? y + vs : 0;
}
lay_lu lay_tcell_h(const lay_trow *rows, uint32_t r0, uint32_t n, lay_lu vs) {
    if (rows[r0].gone) return 0;
    lay_lu h = rows[r0].h;
    for (uint32_t r = r0 + 1; r < r0 + n; r++) if (!rows[r].gone) h += vs + rows[r].h;
    return h;
}
