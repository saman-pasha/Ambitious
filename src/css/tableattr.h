/* src/css/tableattr.h -- what a table element's attributes ask of it and of its parts (HTML 15.3.10; as Blink maps them,
   measured on tests/pages/tableattrs.html): border, frame, rules, bordercolor and cellpadding, as declarations' text that the
   cascade (src/css/css.c) puts in a rule of a hint's level: one for the table, one for all its cells, one for its row
   groups, one for its colgroups. A unit that includes this has said amb_interface(dom) first */
#ifndef AMB_CSS_TABLEATTR_H
#define AMB_CSS_TABLEATTR_H
#include <stddef.h>
#include <stdint.h>

/* the parts of a table that its attributes ask something of */
typedef enum css_table_part { CSS_TABLE_ITSELF, CSS_TABLE_CELLS, CSS_TABLE_GROUPS, CSS_TABLE_COLGROUPS } css_table_part;

/* the declarations the table element x asks of a part of it, in out (cap: its room, 400 enough): their length, 0 for none */
size_t css_table_attrs(const dom_document *d, uint32_t x, css_table_part part, char *out, size_t cap);

/* a legacy colour value (HTML 2.4.6: bgcolor, bordercolor, text, a font's color), RGBA with alpha in the low byte: 1, or 0
   when it is none (empty, transparent); any other text is one */
int css_legacy_color(const char *t, size_t n, uint32_t *rgba);
#endif
