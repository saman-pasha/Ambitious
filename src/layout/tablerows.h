/* src/layout/tablerows.h -- the heights of a table's rows and row groups (CSS Tables 3, 3.8), as Blink's
   table_layout_utils.cc reckons them: what a row group's height, a cell spanning rows or the table's own height leaves over
   shared out among rows and groups, percentages among them, and the rows and groups that visibility: collapse takes out.
   Arithmetic alone, in Blink's LayoutUnits: src/layout/layout.c lays the cells out (lay_table). Held to Chromium 159 on
   the tables of tests/pages/tablerows.html and tests/pages/tablegone.html and on some thousands of random ones
   (PLAN.md 12be) */
#ifndef AMB_LAYOUT_TABLEROWS_H
#define AMB_LAYOUT_TABLEROWS_H
#include <stdint.h>
#include <stddef.h>

/* a length in 64ths of a px, Blink's LayoutUnit: a float's or a double's truncated, MulDiv's quotient truncated */
typedef int64_t lay_lu;
lay_lu lay_lu_f(float v);
lay_lu lay_lu_d(double v);
float lay_lu_fl(lay_lu u);
lay_lu lay_lu_muldiv(lay_lu a, lay_lu b, lay_lu c);
/* p percent of u */
lay_lu lay_lu_pct(float p, lay_lu u);

/* a row group: its element (0: rows directly in the table, an anonymous group of them), its first row and its rows'
   count, its box, whether it is a body (no head or foot), whether a height of its own constrains it, whether it is taken
   out (visibility: collapse), its height's percentage (negative: none), its offset in the table's content box and its
   height (placed: its rows'; before that the one it takes its share of the table's by) */
typedef struct lay_tsec { uint32_t el, row0, nrows, box; uint8_t body, constrained, gone; float pct; lay_lu y, h; } lay_tsec;
/* a row: its element, its group, its box, its height, its offset in its group, its cells' baseline from its top (base;
   negative: none), the deepest descent under it (desc), the least room its cells keep below their content (low; negative:
   none), whether a height of its own or a cell's constrains it, whether a cell spanning rows begins in it, whether it is
   taken out; its height's percentage, the largest of its own and its cells' (negative: none); kind is lay_trows_grow's */
typedef struct lay_trow {
    uint32_t el, sec, box;
    lay_lu h, y, base, desc, low;
    uint8_t constrained, rspan_start, gone, kind;
    float pct;
} lay_trow;
/* a cell spanning rows: its first row, their count, the least height it asks of them */
typedef struct lay_trspan { uint32_t row, n; lay_lu min; } lay_trspan;

/* what the n rows from r0 lack of the height want, the spacing vs between them, shared out to them: a rowspan's (rowspan),
   or a group's, which their percentages take (basis; negative: none definite) */
void lay_trows_grow(lay_trow *rows, uint32_t r0, uint32_t n, lay_lu want, int rowspan, lay_lu vs, lay_lu basis);
/* the n groups' heights as their rows' cells ask, with the spacing between the rows: taken before the cells spanning rows
   share anything out, for what those add counts in no group's share of the table's height (measured: a table of a given
   height is so much taller than it) */
void lay_tsecs_sum(lay_tsec *secs, size_t n, const lay_trow *rows, lay_lu vs);
/* the cells spanning rows, each sharing out what its rows lack */
void lay_trspans_grow(lay_trspan *sp, size_t n, lay_trow *rows, lay_lu vs);
/* a group's rows: its percentages held to 100 in all, its own height h (0 for none), where it is more than theirs, shared
   out to them */
void lay_tsec_size(lay_tsec *sg, lay_trow *rows, lay_lu h, lay_lu vs);
/* the height the n groups take as their rows are, with the spacing about them */
lay_lu lay_tsecs_total(const lay_tsec *secs, size_t n, const lay_trow *rows, lay_lu vs);
/* the table's content height shared among its n groups, each one's share then among its rows; 1 when they grew */
int lay_tsecs_grow(lay_tsec *secs, size_t n, lay_trow *rows, lay_lu height, lay_lu vs);
/* the groups and their rows placed, those taken out of no height, the groups' heights what is left of their rows' (one of
   no rows keeps its own, and has no spacing before it); the grid's height, with the spacing about it */
lay_lu lay_tsecs_place(lay_tsec *secs, size_t n, lay_trow *rows, lay_lu vs);
/* the height of a cell of the n rows from r0 as they are placed */
lay_lu lay_tcell_h(const lay_trow *rows, uint32_t r0, uint32_t n, lay_lu vs);

#endif
