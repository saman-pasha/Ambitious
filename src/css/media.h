/* src/css/media.h -- media queries (Media Queries 4 and 5) and an img's sizes, in the environment a page is seen in
   (src/css/media.c): the one evaluator the cascade, matchMedia, the media attributes, @import, <picture>, sizes and the
   CSS Object Model's mediaText share. Include it after <vector.pl>. */
#ifndef AMB_MEDIA_H
#define AMB_MEDIA_H
#include <stdint.h>
#include <stddef.h>
#include "cssom.h"
#include "cssom_int.h"

/* what a query is asked of: the viewport and the screen in CSS px, the device's px to one of them; the initial font's size and
   its x-height, its capitals' height, the advance of its 0 and of its U+6C34, and its line's height, in px; the reader's
   scheme and wish for less motion; whether the document's scripts run */
typedef struct css_menv { double view_w, view_h, screen_w, screen_h, dppx, em, ex, cap, ch, ic, lh; int dark, reduce, scripting; } css_menv;
/* the initial font's part, for its size in px */
void css_menv_font(css_menv *e, double em);
/* the environment the cascade is in (src/css/css.c: css_set_env, css_set_screen, css_set_scripting) */
void css_media_env(css_menv *e);

/* the media query list whose tokens are [a, b) (t): whether one of its queries holds, or it has none; the list as Chromium
   writes it appended to out: its names in lower case, its values simplified, `not all` for a query that is none */
int css_media_list(const css_menv *e, const char *p, const vector<css_omt> *tk, uint32_t a, uint32_t b, vector<char> *out);
int css_media_text(const css_menv *e, const char *t, size_t n, vector<char> *out);
/* the source size the sizes attribute t gives in e, in CSS px */
double css_media_sizes(const css_menv *e, const char *t, size_t n);
#endif
