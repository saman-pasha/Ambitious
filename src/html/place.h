/* src/html/place.h -- where the scripts and the event handler attributes of the page last parsed stand in its text
   (src/html/place.c): lines and columns from 1, columns in UTF-16 units */
#ifndef AMBITIOUS_HTML_PLACE_H
#define AMBITIOUS_HTML_PLACE_H
typedef struct html_place {
    uint32_t node, gen;         /* the element; none (0): the document */
    uint32_t line, col;         /* its start tag's end: where a script's text and a handler's begin; the document's end */
    uint32_t end_line, end_col; /* a script's end tag's end */
} html_place;
/* the tree builder's: a parse of d begun, an element made for token t, the text in[0..n) read to its end */
void html_place_start(void);
void html_place_note(const html_parser *p, uint32_t t, uint32_t node, uint32_t gen);
void html_place_end(const html_parser *p, const dom_document *d, const char *in, size_t n);
/* the i-th place of the last page parsed, when that was d: 0 past the last */
int html_place_at(const dom_document *d, size_t i, html_place *out);
#endif
