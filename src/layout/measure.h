/* src/layout/measure.h -- the fonts' side of the cascade: which face draws a font the cascade resolved, and its
   measures. A unit that includes this has said amb_interface(css) and amb_interface(net) first */
#ifndef AMB_LAYOUT_MEASURE_H
#define AMB_LAYOUT_MEASURE_H
#include <stdint.h>
#include <vector.pl>

/* the @font-face record that is the family fam (lower case, no spaces, as the cascade resolved it) at a weight and
   style: of the family's faces, those webface gives a face (each record's index in the fonts; -1 none), the one of the
   style asked for if there is one, then of the nearest weight; 0 for none */
uint32_t lay_web_record(const css_style *st, const vector<int32_t> *webface, const char *fam, double weight, int italic);

/* the cascade given the fonts' measures (src/css/measure.h), once a process: before the first cascade */
void layout_measures(void);

#endif
