/* src/css/measure.h -- what the CSS module asks of the fonts: the measures of a font that the units ex, cap, ch, ic
   and lh are of (CSS Values 4, 6.1.1 and 6.1.2). The module has no fonts of its own: layout registers the function that
   knows them (src/layout/measure.c), and the cascade asks it only where such a unit occurs. A unit that includes this
   has said amb_interface(css) and amb_interface(net) first */
#ifndef AMB_CSS_MEASURE_H
#define AMB_CSS_MEASURE_H
#include <stdint.h>

/* a font as the cascade resolved it: its family (font-family's word: a built-in face's, or one an @font-face gave), its
   size in px, its weight, whether italic, and whether its text is set upright in vertical lines (ch and ic are then its
   glyphs' advances down the line) */
typedef struct css_fontof { char fam[32]; double size, weight; int italic, upright; } css_fontof;
/* its measures in px: its x-height, its capitals' height, the advances of 0 and of U+6C34, and a line's height under
   line-height: normal */
typedef struct css_measures { double ex, cap, ch, ic, line; } css_measures;

/* the measures of f into *m; s the store whose @font-face records its family may be one of, net the loader that holds
   their bytes (0: none). 0 when it knows none */
typedef int (*css_measure_fn)(const css_style *s, const net_loader *net, const css_fontof *f, css_measures *m);
void css_set_measure(css_measure_fn fn);

#endif
