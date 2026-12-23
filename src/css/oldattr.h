/* src/css/oldattr.h -- what the old attributes of HTML's elements ask of their style (HTML 15.3 and 15.4, as Blink maps them;
   measured on tests/pages/oldattrs.html): an hr's size, noshade, color and align; the align, hspace, vspace and border of an
   image, an image button, an object, an embed and an iframe; a br's clear; the type of a list and of its items; the wrap of a
   pre and of a textarea; a font's face; the body's margins; the background of the body, of a table and of its parts. (A
   table's others are src/css/tableattr.h's, those of one attribute and one property css.c's css_hints.) A unit that includes
   this has said amb_interface(dom) first */
#ifndef AMB_CSS_OLDATTR_H
#define AMB_CSS_OLDATTR_H
#include <stdint.h>

/* the declarations the attributes of x, an HTML element, ask of it, as text on to out: 0 for none */
int css_old_attrs(const dom_document *d, uint32_t x, vector<char> *out);
#endif
